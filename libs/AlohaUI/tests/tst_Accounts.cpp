// SPDX-License-Identifier: GPL-3.0-or-later
// Batch 5 against MockServer: several accounts (G04) — listed, switched,
// removed, each with its own token, cache, settings and break reminder; the
// sign-in screen (G06) and the safety pledge (G95); a profile's tabs, header
// extras and relationship menu (G59, G60, G61); Edit profile (G58).
//
// Nothing here touches the person's keychain, settings, cache or browser:
// the credential store is an in-memory one, QSettings writes to a temporary
// directory, QStandardPaths is in test mode, and http(s) URLs that the
// sign-in would hand to the browser are caught by a URL handler.

#include <QJsonObject>
#include <QTest>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrlQuery>

#include "aloha/network/OAuthFlow.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/AccountsModel.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/ProfileEditor.h"
#include "aloha/ui/SafetyPledge.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SignInController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {
const QString kHost = QStringLiteral("cloud.example");
const QString kAliceToken = QStringLiteral("mock-access-token");
const QString kBobToken = QStringLiteral("token-bob");
}  // namespace

/// Catches what the sign-in would open in the person's browser.
class BrowserCatcher : public QObject {
    Q_OBJECT
public:
    QList<QUrl> opened;
public slots:
    void open(const QUrl& url) { opened.append(url); }
};

class TestAccounts : public QObject {
    Q_OBJECT

private:
    QTemporaryDir settingsDir_;
    BrowserCatcher browser_;
    std::unique_ptr<platform::MemoryCredentialStore> credentials_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<TimelineModel> timeline_;
    std::unique_ptr<ThreadModel> thread_;
    std::unique_ptr<ComposerController> composer_;
    std::unique_ptr<NotificationModel> notifications_;
    std::unique_ptr<SessionController> session_;
    QString alice_;
    QString bob_;

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const QString& suffix : {QString(), QStringLiteral("-wal"),
                                      QStringLiteral("-shm")}) {
            QFile::remove(path + suffix);
        }
    }

    /// An account on the mock server, as a previous run left it.
    QString seed(const QString& username, const QString& serverId, const QString& token,
                 int sortIndex, bool expired = false)
    {
        store::Database db(store::Database::defaultFilePath());
        if (!db.open()) {
            return {};
        }
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = kHost;
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = username + QStringLiteral("@cloud.example");
        a.displayName = username;
        a.serverAccountId = serverId;
        a.sortIndex = sortIndex;
        a.needsReauthentication = expired;
        a.capabilities.apiBase = a.apiBase;
        a.capabilities.softwareName = QStringLiteral("nextcloud social");
        const QString id = accounts.upsert(a);
        if (!token.isEmpty()) {
            credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService),
                                id, token);
        }
        server_->setAccountForToken(token, serverId, username);
        return id;
    }

    void seedRegistration()
    {
        network::ClientRegistration registration;
        registration.clientId = QStringLiteral("mock-client-id");
        registration.clientSecret = QStringLiteral("mock-client-secret");
        registration.redirectUri = QStringLiteral("http://127.0.0.1:41337/oauth-callback");
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kClientService), kHost,
                            QString::fromUtf8(QJsonDocument(registration.toJson()).toJson()));
    }

    void seedTwo(bool bobExpired = false)
    {
        alice_ = seed(QStringLiteral("alice"), QStringLiteral("1"), kAliceToken, 0);
        bob_ = seed(QStringLiteral("bob"), QStringLiteral("2"), bobExpired ? QString() : kBobToken,
                    1, bobExpired);
        seedRegistration();
        QSettings().setValue(QStringLiteral("session/lastAccountId"), alice_);
    }

    void start()
    {
        timeline_ = std::make_unique<TimelineModel>();
        thread_ = std::make_unique<ThreadModel>();
        composer_ = std::make_unique<ComposerController>();
        notifications_ = std::make_unique<NotificationModel>();
        session_ = std::make_unique<SessionController>(
            timeline_.get(), thread_.get(), composer_.get(), notifications_.get(), nullptr,
            server_.get());
        session_->setExternalUrlOpener([](const QUrl&) {});
    }

    [[nodiscard]] QList<MockServer::LoggedRequest> requests(const QByteArray& method,
                                                            const QString& suffix) const
    {
        return server_->requestsTo(method, suffix);
    }
    [[nodiscard]] static QUrlQuery form(const MockServer::LoggedRequest& r)
    {
        return QUrlQuery(QString::fromUtf8(r.body));
    }
    [[nodiscard]] static QUrlQuery query(const MockServer::LoggedRequest& r)
    {
        return QUrlQuery(r.url);
    }
    [[nodiscard]] static int cached(const QString& accountId)
    {
        store::Database db(store::Database::defaultFilePath());
        if (!db.open()) {
            return -1;
        }
        store::TimelineRepository repo(db);
        return repo.count(accountId, QStringLiteral("home"));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaAccounts"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
        // The approval page never reaches the person's browser.
        QDesktopServices::setUrlHandler(QStringLiteral("https"), &browser_, "open");
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &browser_, "open");
    }

    void cleanupTestCase()
    {
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
        QDesktopServices::unsetUrlHandler(QStringLiteral("http"));
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        browser_.opened.clear();
    }

    void cleanup()
    {
        session_.reset();
        composer_.reset();
        thread_.reset();
        notifications_.reset();
        timeline_.reset();
        server_.reset();
        platform::CredentialStore::setOverride(nullptr);
        credentials_.reset();
        removeCache();
    }

    // ---- G04: several accounts ------------------------------------------

    void everyAccountIsListedAndTheLastShownComesBack()
    {
        seedTwo();
        QSettings().setValue(QStringLiteral("session/lastAccountId"), bob_);
        start();
        AccountsModel* accounts = session_->accounts();
        QCOMPARE(accounts->count(), 2);
        QCOMPARE(accounts->idAt(0), alice_);
        QCOMPARE(accounts->idAt(1), bob_);
        QCOMPARE(session_->handle(), QStringLiteral("bob@cloud.example"));
        QVERIFY(accounts->data(accounts->index(1), AccountsModel::ActiveRole).toBool());
        QVERIFY(!accounts->data(accounts->index(0), AccountsModel::ActiveRole).toBool());
        QCOMPARE(accounts->data(accounts->index(0), AccountsModel::HandleRole).toString(),
                 QStringLiteral("@alice@cloud.example"));
        // Bob's requests carry Bob's token.
        QTRY_VERIFY(!requests("GET", QStringLiteral("/api/v1/timelines/home")).isEmpty());
        QCOMPARE(requests("GET", QStringLiteral("/api/v1/timelines/home")).last().authorization,
                 QByteArray("Bearer token-bob"));
    }

    void switchingShowsTheOtherAccountWithItsOwnCacheAndSettings()
    {
        seedTwo();
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        QTRY_COMPARE(cached(alice_), 20);
        session_->settings()->setShowBoosts(false);
        session_->openProfile(QStringLiteral("7"));
        QTRY_VERIFY(session_->profile()->open());

        QSignalSpy switched(session_.get(), &SessionController::accountSwitched);
        server_->clearLog();
        session_->switchAccount(bob_);
        QCOMPARE(switched.count(), 1);
        QCOMPARE(session_->handle(), QStringLiteral("bob@cloud.example"));
        QCOMPARE(session_->selfAccountId(), QStringLiteral("2"));
        // What Alice had open closes; Bob's settings are his own.
        QVERIFY(!session_->profile()->open());
        QVERIFY(session_->settings()->showBoosts());
        QCOMPARE(session_->accounts()->activeId(), bob_);
        QCOMPARE(QSettings().value(QStringLiteral("session/lastAccountId")).toString(), bob_);
        QTRY_COMPARE(cached(bob_), 20);
        for (const auto& r : server_->requests()) {
            if (!r.authorization.isEmpty()) {
                QCOMPARE(r.authorization, QByteArray("Bearer token-bob"));
            }
        }
        // Alice's cache is still hers, and comes back with her settings.
        QCOMPARE(cached(alice_), 20);
        session_->switchAccount(alice_);
        QVERIFY(!session_->settings()->showBoosts());
        QCOMPARE(timeline_->rowCount(), 20);   // from her cache, at once
    }

    void pendingCountsChoiceNeverLeaksToAnotherAccountAndIsReplayedOnReturn()
    {
        const QString route = QStringLiteral("/api/v1/social/counts");
        server_->setSocial(QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), true}});
        seedTwo();
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        server_->setSilent(route);
        session_->settings()->setShowCounts(true);
        QTRY_COMPARE(requests("PATCH", route).size(), 1);
        const QString alicePending = QStringLiteral("accounts/%1/countsPending").arg(alice_);
        QVERIFY(QSettings().value(alicePending).toBool());
        // Bob has a different server preference. Its GET and Alice's old
        // write response arrive after the account switch.
        server_->setSocial(QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), true}});
        session_->switchAccount(bob_);
        QCOMPARE(session_->accounts()->activeId(), bob_);
        QVERIFY(!session_->settings()->showCounts());
        server_->setSilent({});
        QTRY_COMPARE(requests("GET", route).size(), 2);
        QVERIFY(!session_->settings()->showCounts());
        QVERIFY(!QSettings().contains(QStringLiteral("accounts/%1/countsPending").arg(bob_)));
        QCOMPARE(requests("PATCH", route).size(), 1);
        session_->switchAccount(alice_);
        QTRY_COMPARE(requests("PATCH", route).size(), 2);
        QCOMPARE(requests("PATCH", route).last().authorization, QByteArray("Bearer mock-access-token"));
        QTRY_VERIFY(!QSettings().contains(alicePending));
        QVERIFY(session_->settings()->showCounts());
        QVERIFY(QSettings().value(QStringLiteral("accounts/%1/showCounts").arg(alice_)).toBool());
    }

    void searchAndDiscoverAreEachAccountsOwn()
    {
        // What everybody at this computer shared before.
        QSettings().setValue(QStringLiteral("search/recent"),
                             QStringList{QStringLiteral("whose?")});
        seedTwo();
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        SearchController* search = session_->search();
        QVERIFY(search->recentSearches().isEmpty());
        search->setQuery(QStringLiteral("alices secret"));
        search->searchNow();
        search->loadDiscovery();
        QTRY_VERIFY(search->hasResults());
        QTRY_VERIFY(search->suggestions()->rowCount() > 0);
        QCOMPARE(search->recentSearches().size(), 1);

        // A question asked as Alice is not answered to Bob.
        search->setQuery(QStringLiteral("another"));
        search->searchNow();
        search->directory()->load(network::Endpoint::discovery::directory(
            QStringLiteral("active"), true, 0));
        session_->switchAccount(bob_);
        QTest::qWait(30);
        QVERIFY(search->query().isEmpty());
        QVERIFY(!search->searching());
        QVERIFY(!search->hasResults());
        QCOMPARE(search->suggestions()->rowCount(), 0);
        QCOMPARE(search->directory()->rowCount(), 0);
        QVERIFY(search->recentSearches().isEmpty());
        // His own suggestions are asked for.
        server_->clearLog();
        search->loadDiscovery();
        QTRY_VERIFY(!requests("GET", QStringLiteral("/api/v2/suggestions")).isEmpty());

        session_->switchAccount(alice_);
        QCOMPARE(search->recentSearches().size(), 2);
        session_->removeAccount(alice_);
        QVERIFY(!QSettings().contains(
            QStringLiteral("accounts/%1/recentSearches").arg(alice_)));
    }

    void theShortcutsSwitchByRow()
    {
        seedTwo();
        start();
        session_->switchToAccountAt(1);
        QCOMPARE(session_->accounts()->activeId(), bob_);
        session_->switchToAccountAt(5);   // nobody there: nothing happens
        QCOMPARE(session_->accounts()->activeId(), bob_);
        session_->switchToAccountAt(0);
        QCOMPARE(session_->accounts()->activeId(), alice_);
#if defined(Q_OS_MACOS)
        QCOMPARE(AccountsModel::shortcutText(0), QStringLiteral("⌃⌘1"));
#else
        QCOMPARE(AccountsModel::shortcutText(0), QStringLiteral("Ctrl+Shift+1"));
#endif
        QVERIFY(AccountsModel::shortcutText(9).isEmpty());
    }

    void theBreakReminderFollowsTheAccount()
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::Mastodon43);
        seedTwo();
        start();
        BreakReminderPreference* pref = session_->breakReminderPreference();
        // A Mastodon keeps the choice on this computer, once that is known.
        QTRY_COMPARE(QSettings().value(QStringLiteral("accounts/%1/breakReminder/storage")
                                           .arg(alice_)).toString(),
                     QStringLiteral("device"));
        pref->setMinutes(20);
        QCOMPARE(session_->breakReminder()->limitMinutes(), 20);
        session_->switchAccount(bob_);
        QVERIFY(pref->minutes() != 20);
        QCOMPARE(session_->breakReminder()->limitMinutes(), pref->minutes());
        session_->switchAccount(alice_);
        QCOMPARE(pref->minutes(), 20);
        QCOMPARE(session_->breakReminder()->limitMinutes(), 20);
    }

    void removingTheAccountShowingShowsTheNextAndForgetsEverything()
    {
        seedTwo();
        start();
        QTRY_COMPARE(cached(alice_), 20);
        session_->settings()->setShowBoosts(false);
        QVERIFY(QSettings().contains(QStringLiteral("accounts/%1/showBoosts").arg(alice_)));
        QSignalSpy asked(session_.get(), &SessionController::removeAccountConfirmationRequested);
        session_->requestRemoveAccount(alice_);
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked.front().at(1).toString(), QStringLiteral("@alice@cloud.example"));

        session_->removeAccount(alice_);
        QCOMPARE(session_->accounts()->count(), 1);
        QCOMPARE(session_->handle(), QStringLiteral("bob@cloud.example"));
        QVERIFY(session_->signedIn());
        QVERIFY(!credentials_->retrieve(
            QString::fromLatin1(platform::CredentialStore::kTokenService), alice_));
        QCOMPARE(cached(alice_), 0);
        QVERIFY(!QSettings().contains(QStringLiteral("accounts/%1/showBoosts").arg(alice_)));
        QTRY_COMPARE(requests("POST", QStringLiteral("/oauth/revoke")).size(), 1);
        const auto revoke = requests("POST", QStringLiteral("/oauth/revoke")).front();
        QCOMPARE(form(revoke).queryItemValue(QStringLiteral("token")), kAliceToken);
        QVERIFY(revoke.authorization.isEmpty());
    }

    void removingAnotherAccountRevokesItsOwnToken()
    {
        seedTwo();
        start();
        session_->removeAccount(bob_);
        QCOMPARE(session_->handle(), QStringLiteral("alice@cloud.example"));
        QVERIFY(session_->signedIn());
        QCOMPARE(session_->accounts()->count(), 1);
        QTRY_COMPARE(requests("POST", QStringLiteral("/oauth/revoke")).size(), 1);
        QCOMPARE(form(requests("POST", QStringLiteral("/oauth/revoke")).front())
                     .queryItemValue(QStringLiteral("token")),
                 kBobToken);
    }

    void removingAnAccountRevokesItsNextcloudAppPassword()
    {
        // The app password reaches Files, Talk and the rest of the Nextcloud:
        // it is revoked there and taken out of the keychain, for an account
        // that is not the one showing too.
        seedTwo();
        const QJsonObject nc{{QStringLiteral("server"), QStringLiteral("https://cloud.example/")},
                             {QStringLiteral("loginName"), QStringLiteral("bob")},
                             {QStringLiteral("appPassword"), QStringLiteral("nc-secret")}};
        credentials_->store(QStringLiteral("com.nextcloud.AlohaSocial.nextcloud"), bob_,
                            QString::fromUtf8(QJsonDocument(nc).toJson(QJsonDocument::Compact)));
        start();
        session_->removeAccount(bob_);
        QVERIFY(!credentials_->retrieve(QStringLiteral("com.nextcloud.AlohaSocial.nextcloud"), bob_));
        QTRY_COMPARE(requests("DELETE", QStringLiteral("/ocs/v2.php/core/apppassword")).size(), 1);
        const auto revoke = requests("DELETE", QStringLiteral("/ocs/v2.php/core/apppassword")).front();
        QCOMPARE(revoke.authorization, QByteArray("Basic " + QByteArray("bob:nc-secret").toBase64()));
    }

    void removingTheLastAccountReturnsToTheSignInScreen()
    {
        alice_ = seed(QStringLiteral("alice"), QStringLiteral("1"), kAliceToken, 0);
        seedRegistration();
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        session_->signOut();
        QVERIFY(!session_->signedIn());
        QVERIFY(!session_->hasAccount());
        QVERIFY(!session_->connected());
        QCOMPARE(timeline_->rowCount(), 0);
        QCOMPARE(session_->accounts()->count(), 0);
        QCOMPARE(session_->signInFlow()->purpose(), QStringLiteral("first"));
        QCOMPARE(session_->signInFlow()->phase(), SignInController::Phase::Idle);
    }

    void anExpiredAccountStaysListedAndSignsInAgainAsItself()
    {
        seedTwo(true);
        start();
        AccountsModel* accounts = session_->accounts();
        QVERIFY(accounts->data(accounts->index(1), AccountsModel::ExpiredRole).toBool());
        server_->clearLog();
        session_->switchAccount(bob_);
        QVERIFY(session_->sessionExpired());
        QVERIFY(!session_->signedIn());
        QTest::qWait(30);
        QCOMPARE(server_->requests().size(), 0);   // nothing is sent as Bob

        QSignalSpy shown(session_.get(), &SessionController::signInRequested);
        session_->signInAgain(bob_);
        QCOMPARE(shown.count(), 1);
        SignInController* flow = session_->signInFlow();
        QCOMPARE(flow->purpose(), QStringLiteral("again"));
        QCOMPARE(flow->againHandle(), QStringLiteral("@bob@cloud.example"));
        // Its own server, straight to the approval page in the browser.
        QTRY_COMPARE(flow->phase(), SignInController::Phase::Authorising);
        QVERIFY(session_->signingIn());
        QTRY_COMPARE(browser_.opened.size(), 1);
        QVERIFY(browser_.opened.front().path().endsWith(QLatin1String("/oauth/authorize")));

        models::Account me;
        me.id = QStringLiteral("2");
        me.username = QStringLiteral("bob");
        me.acct = QStringLiteral("bob");
        me.displayName = QStringLiteral("Bob");
        flow->finish(QStringLiteral("token-bob-2"), me);
        QCOMPARE(session_->accounts()->count(), 2);   // the same row, renewed
        QCOMPARE(session_->accounts()->activeId(), bob_);
        QVERIFY(session_->signedIn());
        QVERIFY(!session_->sessionExpired());
        QCOMPARE(*credentials_->retrieve(
                     QString::fromLatin1(platform::CredentialStore::kTokenService), bob_),
                 QStringLiteral("token-bob-2"));
        QVERIFY(!accounts->data(accounts->index(1), AccountsModel::ExpiredRole).toBool());
    }

    void anExpiredAccountsModesAskForNothing()
    {
        // Finding 12 — the modes of an expired account read their cache,
        // never the public timeline as a guest.
        alice_ = seed(QStringLiteral("alice"), QStringLiteral("1"), QString(), 0, true);
        start();
        QVERIFY(session_->sessionExpired());
        server_->clearLog();
        session_->photos()->refresh();
        session_->video()->refresh();
        session_->video()->loadOlder();
        QTest::qWait(30);
        QCOMPARE(server_->requests().size(), 0);
        QCOMPARE(session_->photos()->source(), QStringLiteral("home"));
    }

    void addingAnAccountKeepsTheCurrentOneUntilItHasSignedIn()
    {
        seedTwo();
        start();
        QSignalSpy shown(session_.get(), &SessionController::signInRequested);
        QVERIFY(session_->actionEnabled(QStringLiteral("account.add")));
        QVERIFY(session_->performAction(QStringLiteral("account.add")));
        QCOMPARE(shown.count(), 1);
        SignInController* flow = session_->signInFlow();
        QCOMPARE(flow->purpose(), QStringLiteral("add"));

        flow->probe(QStringLiteral("@carol@cloud.example"));
        QCOMPARE(flow->phase(), SignInController::Phase::Probing);
        QTRY_COMPARE(flow->phase(), SignInController::Phase::Found);
        QCOMPARE(flow->serverTitle(), QStringLiteral("Example"));
        QCOMPARE(flow->apiBase(), QStringLiteral("https://cloud.example/"));
        QCOMPARE(flow->rules().size(), 0);
        // Still Alice.
        QCOMPARE(session_->handle(), QStringLiteral("alice@cloud.example"));
        QVERIFY(session_->signedIn());

        flow->authorise();
        QTRY_COMPARE(browser_.opened.size(), 1);
        server_->setAccountForToken(QStringLiteral("token-carol"), QStringLiteral("5"),
                                    QStringLiteral("carol"));
        models::Account me;
        me.id = QStringLiteral("5");
        me.username = QStringLiteral("carol");
        me.acct = QStringLiteral("carol");
        flow->finish(QStringLiteral("token-carol"), me);
        QCOMPARE(session_->accounts()->count(), 3);
        QCOMPARE(session_->accounts()->idAt(2), session_->accounts()->activeId());
        QCOMPARE(session_->handle(), QStringLiteral("carol@cloud.example"));
        QTRY_VERIFY(!requests("GET", QStringLiteral("/api/v1/timelines/home")).isEmpty());
        QCOMPARE(requests("GET", QStringLiteral("/api/v1/timelines/home")).last().authorization,
                 QByteArray("Bearer token-carol"));
    }

    // ---- G06: the sign-in screen ----------------------------------------

    void aServerOrAHandleIsAnAddress()
    {
        QVERIFY(SignInController::isValidAddress(QStringLiteral("cloud.example.com")));
        QVERIFY(SignInController::isValidAddress(QStringLiteral("@you@cloud.example.com")));
        QVERIFY(SignInController::isValidAddress(QStringLiteral("https://cloud.example.com/nc")));
        QVERIFY(!SignInController::isValidAddress(QStringLiteral("nonsense")));
        QVERIFY(!SignInController::isValidAddress(QString()));
        SignInController flow(server_.get());
        flow.probe(QStringLiteral("nonsense"));
        QCOMPARE(flow.phase(), SignInController::Phase::Failed);
        QVERIFY(flow.errorMessage().startsWith(QStringLiteral("That doesn't look like")));
        QVERIFY(!flow.offersServerSnippet());
    }

    void aServerWithoutTheRulesIsFound()
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudNoRewrite);
        SignInController flow(server_.get());
        flow.probe(QStringLiteral("cloud.example"));
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Found);
        QCOMPARE(flow.apiBase(), QStringLiteral("https://cloud.example/index.php/apps/social/"));
        QCOMPARE(flow.attempted().size(), 3);
        QVERIFY(flow.capabilities().isNextcloudSocial());
        flow.reset();
        QCOMPARE(flow.phase(), SignInController::Phase::Idle);
        QVERIFY(flow.apiBase().isEmpty());
    }

    void aServerNobodyAnswersForIsSaidInOneLine()
    {
        SignInController flow(server_.get());
        QSignalSpy copied(&flow, &SignInController::snippetCopied);
        flow.probe(QStringLiteral("elsewhere.example"));
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Failed);
        QCOMPARE(flow.attempted(),
                 (QStringList{QStringLiteral("https://elsewhere.example/"),
                              QStringLiteral("https://elsewhere.example/index.php/apps/social/"),
                              QStringLiteral("https://elsewhere.example/apps/social/")}));
        QVERIFY(flow.offersServerSnippet());
        QCOMPARE(flow.errorMessage(),
                 QStringLiteral("Could not find Aloha Social or a Mastodon-compatible API at that address."));
        flow.copyServerSnippet();
        QCOMPARE(copied.count(), 1);
        QVERIFY(QGuiApplication::clipboard()->text().contains(
            QStringLiteral("RewriteRule ^/?api/(.*)$")));
    }

    void anApiAddressTypedByHandIsUsedAsTyped()
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudNoRewrite);
        SignInController flow(server_.get());
        flow.useManualBase(QStringLiteral("cloud.example/index.php/apps/social"));
        // And straight on to its approval page, like Continue.
        QTRY_COMPARE(browser_.opened.size(), 1);
        QCOMPARE(flow.phase(), SignInController::Phase::Authorising);
        QCOMPARE(flow.apiBase(), QStringLiteral("https://cloud.example/index.php/apps/social/"));
        flow.cancel();
        flow.useManualBase(QStringLiteral("http://cloud.example/"));
        QCOMPARE(flow.phase(), SignInController::Phase::Failed);
    }

    void aGuestLooksAroundTheServerItFound()
    {
        start();
        QVERIFY(!session_->connected());
        SignInController* flow = session_->signInFlow();
        flow->probe(QStringLiteral("cloud.example"));
        QTRY_COMPARE(flow->phase(), SignInController::Phase::Found);
        session_->lookAround();
        QVERIFY(session_->connected());
        QVERIFY(!session_->signedIn());
        QTRY_VERIFY(timeline_->rowCount() > 0);
        QVERIFY(requests("GET", QStringLiteral("/api/v1/timelines/public")).size() >= 1);
        session_->disconnectFromServer();
        QVERIFY(!session_->connected());
        QCOMPARE(timeline_->rowCount(), 0);
    }

    // ---- G95: the safety pledge -----------------------------------------

    void thePledgeIsAgreedToOncePerComputer()
    {
        SafetyPledge pledge;
        QVERIFY(!pledge.accepted());
        QVERIFY(!pledge.acceptedAt().isValid());
        QSignalSpy spy(&pledge, &SafetyPledge::acceptedChanged);
        pledge.accept();
        QVERIFY(pledge.accepted());
        QCOMPARE(spy.count(), 1);
        pledge.accept();
        QCOMPARE(spy.count(), 1);
        SafetyPledge later;   // another launch
        QVERIFY(later.accepted());
        QVERIFY(later.acceptedAt().isValid());
        // A new version of the text is asked again.
        QSettings().setValue(QStringLiteral("onboarding/pledgeVersion"),
                             SafetyPledge::kVersion - 1);
        QVERIFY(!later.accepted());
    }

    // ---- G61: profile tabs ------------------------------------------------

    void aProfilesTabsEachAskForTheirOwnPosts()
    {
        seedTwo();
        start();
        ProfileController* profile = session_->profile();
        session_->openProfile(QStringLiteral("7"));
        QTRY_VERIFY(profile->timeline()->rowCount() > 2);
        QStringList keys;
        for (const QVariant& t : profile->tabs()) {
            keys.append(t.toMap().value(QStringLiteral("key")).toString());
        }
        QCOMPARE(keys, (QStringList{QStringLiteral("posts"), QStringLiteral("photos"),
                                    QStringLiteral("videos"), QStringLiteral("tagged")}));
        // Posts: no replies, boosts in, the pinned posts first.
        const auto posts = requests("GET", QStringLiteral("/api/v1/accounts/7/statuses"));
        QCOMPARE(posts.size(), 2);
        QCOMPARE(query(posts.at(0)).queryItemValue(QStringLiteral("pinned")),
                 QStringLiteral("true"));
        QCOMPARE(query(posts.at(1)).queryItemValue(QStringLiteral("exclude_replies")),
                 QStringLiteral("true"));
        QVERIFY(!query(posts.at(1)).hasQueryItem(QStringLiteral("exclude_reblogs")));
        QVERIFY(profile->timeline()->data(profile->timeline()->index(0),
                                          TimelineModel::PinnedRole).toBool());

        server_->clearLog();
        profile->setShowBoosts(false);
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).size(), 2);
        QCOMPARE(query(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).last())
                     .queryItemValue(QStringLiteral("exclude_reblogs")),
                 QStringLiteral("true"));

        server_->clearLog();
        profile->setTab(ProfileController::Photos);
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).size(), 1);
        QUrlQuery q = query(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).front());
        QCOMPARE(q.queryItemValue(QStringLiteral("only_media")), QStringLiteral("true"));
        QCOMPARE(q.queryItemValue(QStringLiteral("media_type")), QStringLiteral("image"));

        server_->clearLog();
        profile->setTab(ProfileController::Videos);
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).size(), 1);
        q = query(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).front());
        QCOMPARE(q.queryItemValue(QStringLiteral("media_type")), QStringLiteral("video"));

        server_->clearLog();
        profile->setTab(ProfileController::Tagged);
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1.1/accounts/7/tagged")).size(), 1);
        QTRY_VERIFY(profile->timeline()->rowCount() > 0);
        QCOMPARE(profile->timeline()->statusIdAt(0), QStringLiteral("601"));

        // A featured hashtag narrows Posts, without the pinned ones.
        server_->clearLog();
        profile->setTagFilter(QStringLiteral("#cats"));
        QCOMPARE(profile->tab(), static_cast<int>(ProfileController::Posts));
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).size(), 1);
        q = query(requests("GET", QStringLiteral("/api/v1/accounts/7/statuses")).front());
        QCOMPARE(q.queryItemValue(QStringLiteral("tagged")), QStringLiteral("cats"));
        QVERIFY(!q.hasQueryItem(QStringLiteral("pinned")));
    }

    void myProfileHasSavedFavouritesAndBookmarks()
    {
        seedTwo();
        start();
        ProfileController* profile = session_->profile();
        QVERIFY(session_->performAction(QStringLiteral("account.profile")));
        QTRY_VERIFY(profile->isSelf());
        // Saved and Drafts (G57) are the reader's own, after the web app's tabs.
        const QVariantList tabs = profile->tabs();
        QCOMPARE(tabs.at(tabs.size() - 2).toMap().value(QStringLiteral("key")).toString(),
                 QStringLiteral("saved"));
        QCOMPARE(tabs.last().toMap().value(QStringLiteral("key")).toString(),
                 QStringLiteral("drafts"));
        // The Drafts tab reads no timeline.
        server_->clearLog();
        profile->setTab(ProfileController::Drafts);
        QTest::qWait(50);
        QCOMPARE(server_->requests().size(), 0);
        server_->clearLog();
        profile->setTab(ProfileController::Saved);
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/favourites")).size(), 1);
        QTRY_VERIFY(profile->timeline()->rowCount() > 0);
        QCOMPARE(profile->timeline()->statusIdAt(0), QStringLiteral("301"));
        profile->setSavedKind(QStringLiteral("bookmarks"));
        QTRY_COMPARE(requests("GET", QStringLiteral("/api/v1/bookmarks")).size(), 1);
        QTRY_COMPARE(profile->timeline()->statusIdAt(0), QStringLiteral("201"));
        // The rows act like any other list's.
        session_->toggleFavourite(QStringLiteral("201"));
        QTRY_COMPARE(requests("POST", QStringLiteral("/statuses/201/favourite")).size(), 1);
    }

    // ---- G59: the header's extras ----------------------------------------

    void theHeaderShowsWhatTheServerKnowsAboutThem()
    {
        server_->setFeaturedTags({QStringLiteral("cats"), QStringLiteral("dogs")});
        server_->setFamiliarFollowers(2);
        server_->setMovedAccount(QStringLiteral("8"));
        seedTwo();
        start();
        ProfileController* profile = session_->profile();
        session_->openProfile(QStringLiteral("8"));
        QTRY_COMPARE(profile->featuredTags(),
                     (QStringList{QStringLiteral("cats"), QStringLiteral("dogs")}));
        QTRY_COMPARE(profile->familiarText(),
                     QStringLiteral("Followed by bob and carol, who you follow"));
        QCOMPARE(profile->familiarFaces().size(), 2);
        QCOMPARE(profile->movedHandle(), QStringLiteral("@newhome@new.example"));
        QCOMPARE(profile->movedAccountId(), QStringLiteral("77"));
        QCOMPARE(profile->remoteHost(), QStringLiteral("other.example"));
        QVERIFY(!requests("GET", QStringLiteral("/api/v1/accounts/familiar_followers")).isEmpty());

        // The reader's own profile shows whom they feature instead.
        server_->setRelationship(QStringLiteral("9"),
                                 QJsonObject{{QStringLiteral("endorsed"), true}});
        session_->openProfile(QStringLiteral("1"));
        QTRY_COMPARE(profile->endorsed().size(), 1);
        QCOMPARE(profile->endorsed().front().toMap().value(QStringLiteral("accountId")).toString(),
                 QStringLiteral("9"));
        QVERIFY(profile->familiarText().isEmpty());
        QVERIFY(profile->joinedText().startsWith(QStringLiteral("Here since ")));
    }

    // ---- G60: the relationship menu ---------------------------------------

    void theRelationshipMenuReachesTheServer()
    {
        server_->setRelationship(QStringLiteral("7"),
                                 QJsonObject{{QStringLiteral("followed_by"), true}});
        seedTwo();
        start();
        ProfileController* profile = session_->profile();
        session_->openProfile(QStringLiteral("7"));
        QTRY_VERIFY(profile->relationshipKnown());
        QVERIFY(profile->followedBy());

        profile->toggleFollow();
        QVERIFY(profile->following());   // at once
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/follow")).size(), 1);

        // Observe confirmations before issuing the first operation that emits
        // one. A logged request does not mean its reply is still pending.
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        QSignalSpy failures(profile, &ProfileController::actionFailed);
        QVERIFY(toasts.isValid());
        QVERIFY(failures.isValid());
        profile->toggleShowBoosts();
        QVERIFY(!profile->showingReblogs());
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/follow")).size(), 2);
        QUrlQuery f = form(requests("POST", QStringLiteral("/api/v1/accounts/7/follow")).last());
        QCOMPARE(f.queryItemValue(QStringLiteral("reblogs")), QStringLiteral("false"));
        QCOMPARE(f.queryItemValue(QStringLiteral("notify")), QStringLiteral("false"));

        profile->toggleNotify();
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/follow")).size(), 3);
        f = form(requests("POST", QStringLiteral("/api/v1/accounts/7/follow")).last());
        QCOMPARE(f.queryItemValue(QStringLiteral("reblogs")), QStringLiteral("false"));
        QCOMPARE(f.queryItemValue(QStringLiteral("notify")), QStringLiteral("true"));
        QTRY_VERIFY(profile->notifying());

        profile->toggleEndorse();
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/pin")).size(), 1);
        QTRY_VERIFY(profile->endorsedByMe());

        profile->setNote(QStringLiteral("Met at FOSDEM"));
        QCOMPARE(profile->note(), QStringLiteral("Met at FOSDEM"));
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/note")).size(), 1);
        QCOMPARE(form(requests("POST", QStringLiteral("/api/v1/accounts/7/note")).front())
                     .queryItemValue(QStringLiteral("comment"), QUrl::FullyDecoded),
                 QStringLiteral("Met at FOSDEM"));
        QTRY_COMPARE(toasts.count(), 4);
        // Every operation must actually be confirmed, in the order it reached
        // the server, rather than only producing four arbitrary toasts.
        QCOMPARE(toasts.at(0).at(0).toString(), QStringLiteral("Their boosts are hidden"));
        QCOMPARE(toasts.at(1).at(0).toString(), QStringLiteral("You'll be notified when they post"));
        QCOMPARE(toasts.at(2).at(0).toString(), QStringLiteral("Featured on your profile"));
        QCOMPARE(toasts.at(3).at(0).toString(), QStringLiteral("Note saved"));
        QCOMPARE(failures.count(), 0);

        profile->removeFromFollowers();
        QVERIFY(!profile->followedBy());
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/remove_from_followers"))
                         .size(),
                     1);

        profile->blockDomain();
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/domain_blocks")).size(), 1);
        QCOMPARE(form(requests("POST", QStringLiteral("/api/v1/domain_blocks")).front())
                     .queryItemValue(QStringLiteral("domain")),
                 QStringLiteral("other.example"));
        QVERIFY(profile->domainBlocking());

        // The mute dialog: an hour, and their notifications stay.
        QSignalSpy asked(session_.get(), &SessionController::moderationConfirmationRequested);
        session_->requestMuteAccount(QStringLiteral("7"), profile->displayName());
        QCOMPARE(asked.count(), 1);
        session_->muteAccountFor(QStringLiteral("7"), 3600, false);
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/mute")).size(), 1);
        f = form(requests("POST", QStringLiteral("/api/v1/accounts/7/mute")).front());
        QCOMPARE(f.queryItemValue(QStringLiteral("duration")), QStringLiteral("3600"));
        QCOMPARE(f.queryItemValue(QStringLiteral("notifications")), QStringLiteral("false"));
        QTRY_VERIFY(profile->muting());
        profile->toggleMute();
        QTRY_COMPARE(requests("POST", QStringLiteral("/api/v1/accounts/7/unmute")).size(), 1);
        QTRY_VERIFY(!profile->muting());
    }

    void aRelationshipIsSharedByEveryListAndTheProfile()
    {
        seedTwo();
        start();
        auto* profile = session_->profile();
        auto* suggestions = session_->search()->suggestions();
        auto* directory = session_->search()->directory();
        models::Account account;
        account.id = QStringLiteral("7");
        account.username = QStringLiteral("person7");
        account.acct = account.username;
        suggestions->setAccounts({account});
        directory->setAccounts({account});
        session_->openProfile(account.id);
        const auto role = [](AccountListModel* m, int r) { return m->data(m->index(0), r).toBool(); };
        QTRY_VERIFY(profile->relationshipKnown());
        QTRY_VERIFY(role(suggestions, AccountListModel::RelationshipKnownRole));
        QTRY_VERIFY(role(directory, AccountListModel::RelationshipKnownRole));
        QVERIFY(!profile->following());

        profile->toggleFollow();
        QVERIFY(role(suggestions, AccountListModel::FollowingRole));
        QVERIFY(role(directory, AccountListModel::FollowingRole));
        // Recreate a list while the write is still being reconciled.
        directory->setAccounts({account});
        QVERIFY(role(directory, AccountListModel::FollowingRole));
        suggestions->toggleFollow(0);
        QVERIFY(!profile->following());
        QVERIFY(!role(directory, AccountListModel::FollowingRole));
        QTRY_COMPARE(requests("POST", QStringLiteral("/accounts/7/unfollow")).size(), 1);
        QTRY_VERIFY(!profile->following());
        QTRY_COMPARE(requests("POST", QStringLiteral("/accounts/7/follow")).size(), 1);

        suggestions->toggleMute(0);
        QVERIFY(profile->muting());
        QVERIFY(role(directory, AccountListModel::MutingRole));
        profile->toggleMute();
        QVERIFY(!role(suggestions, AccountListModel::MutingRole));
        QTRY_COMPARE(requests("POST", QStringLiteral("/accounts/7/unmute")).size(), 1);

        server_->setFailStatusActions(true);
        QSignalSpy failure(profile, &ProfileController::actionFailed);
        profile->toggleBlock();
        QVERIFY(role(directory, AccountListModel::BlockingRole));
        QTRY_COMPARE(failure.count(), 1);
        QVERIFY(!role(directory, AccountListModel::BlockingRole));
        QVERIFY(!profile->blocking());
    }

    void staleReadsAndOtherBearersCannotOverwriteRelationships()
    {
        network::ApiClient client;
        client.setNetworkAccessManager(server_.get());
        client.setApiBase(server_->expectedApiBase());
        client.setAccessToken(kAliceToken);
        auto* store = RelationshipStore::forClient(&client);
        QCOMPARE(RelationshipStore::forClient(&client), store);
        models::Relationship before;
        before.id = QStringLiteral("7");
        const quint64 oldRead = store->snapshot();
        store->acceptRead(before, oldRead);
        bool done = false;
        store->mutate(before.id, network::Endpoint::accounts::follow(before.id, true, false),
            [](models::Relationship& r) { r.following = true; }, this,
            [&done](const network::Result<network::Response>& r) { done = bool(r); });
        QVERIFY(store->value(before.id).relationship.following);
        store->acceptRead(before, oldRead);
        QVERIFY(store->value(before.id).relationship.following);
        QTRY_VERIFY(done);
        store->acceptRead(before, oldRead);
        QVERIFY(store->value(before.id).relationship.following);

        // Two concurrent GETs arriving out of order must also prefer the
        // response whose request was dispatched more recently.
        const quint64 firstRead = store->snapshot();
        const quint64 secondRead = store->snapshot();
        store->acceptRead(before, secondRead);
        before.following = true;
        store->acceptRead(before, firstRead);
        QVERIFY(!store->value(before.id).relationship.following);
        // SessionController re-arms authentication checks with the same
        // bearer. Nextcloud app passwords cover distinct routes, not follows.
        client.setAccessToken(kAliceToken);
        client.setNextcloudLogin(QStringLiteral("alice"), QStringLiteral("mock-app-password"));
        QVERIFY(store->value(before.id).known);
        const quint64 previousViewer = store->snapshot();
        client.setAccessToken(kBobToken);
        QVERIFY(!store->value(before.id).known);
        before.following = true;
        store->acceptRead(before, previousViewer);
        QVERIFY(!store->value(before.id).known);
        before.following = false;
        store->acceptRead(before, store->snapshot());
        QVERIFY(store->value(before.id).known);
        QVERIFY(!store->value(before.id).relationship.following);
    }

    void aRefusedRelationshipChangeIsPutBackAndSaid()
    {
        seedTwo();
        start();
        ProfileController* profile = session_->profile();
        session_->openProfile(QStringLiteral("7"));
        QTRY_VERIFY(profile->relationshipKnown());
        server_->setFailStatusActions(true);
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        profile->toggleEndorse();
        QVERIFY(profile->endorsedByMe());
        QTRY_VERIFY(!profile->endorsedByMe());
        QTRY_COMPARE(toasts.count(), 1);
    }

    // ---- G58: edit profile ------------------------------------------------

    void editingTheProfileSendsOnlyWhatChanged()
    {
        seedTwo();
        start();
        ProfileEditor* editor = session_->profileEditor();
        editor->begin();
        QVERIFY(editor->loading());
        QTRY_VERIFY(!editor->loading());
        QCOMPARE(editor->displayName(), QStringLiteral("Alice"));
        QCOMPARE(editor->note(), QStringLiteral("Hello from Alice"));   // source, not HTML
        QCOMPARE(editor->fields().size(), 1);
        QCOMPARE(editor->fields().front().toMap().value(QStringLiteral("value")).toString(),
                 QStringLiteral("https://alice.example"));
        QVERIFY(editor->discoverable());
        QCOMPARE(editor->privacy(), QStringLiteral("public"));
        QVERIFY(!editor->hasChanges());

        editor->setNote(QStringLiteral("Bio"));
        editor->addField();
        editor->setField(1, QStringLiteral("Pronouns"), QStringLiteral("she/her"));
        editor->setLocked(true);
        editor->setPrivacy(QStringLiteral("private"));
        editor->setPrivacy(QStringLiteral("nonsense"));   // ignored
        QVERIFY(editor->hasChanges());
        QSignalSpy saved(editor, &ProfileEditor::saved);
        editor->save();
        QVERIFY(editor->saving());
        QTRY_COMPARE(saved.count(), 1);
        const auto parts = server_->lastProfileUpdate();
        QCOMPARE(parts.value(QStringLiteral("note")), QByteArray("Bio"));
        QCOMPARE(parts.value(QStringLiteral("fields_attributes[1][name]")), QByteArray("Pronouns"));
        QCOMPARE(parts.value(QStringLiteral("locked")), QByteArray("true"));
        QCOMPARE(parts.value(QStringLiteral("source[privacy]")), QByteArray("private"));
        QVERIFY(!parts.contains(QStringLiteral("display_name")));
        QVERIFY(!parts.contains(QStringLiteral("discoverable")));
        QVERIFY(!editor->hasChanges());   // what was saved is the new start
        QCOMPARE(editor->fields().size(), 2);
    }

    void aServerThatOwnsTheNameStillSavesTheRest()
    {
        seedTwo();
        start();
        server_->setManagedIdentity(true);
        ProfileEditor* editor = session_->profileEditor();
        editor->begin();
        QTRY_VERIFY(!editor->loading());
        editor->setDisplayName(QStringLiteral("Alice B."));
        editor->setBot(true);
        QSignalSpy saved(editor, &ProfileEditor::saved);
        editor->save();
        QTRY_COMPARE(saved.count(), 1);
        QVERIFY(editor->managedByServer());
        QVERIFY(editor->error().isEmpty());
        QCOMPARE(requests("PATCH", QStringLiteral("/api/v1/accounts/update_credentials")).size(), 2);
        QVERIFY(!server_->lastProfileUpdate().contains(QStringLiteral("display_name")));
        QCOMPARE(server_->lastProfileUpdate().value(QStringLiteral("bot")), QByteArray("true"));
        QCOMPARE(editor->displayName(), QStringLiteral("Alice"));
    }

    void aNewPictureIsSentWithoutItsMetadataAndRemovedOnTheServer()
    {
        seedTwo();
        start();
        QTemporaryDir dir;
        QImage picture(3000, 1500, QImage::Format_RGB32);
        picture.fill(Qt::darkCyan);
        picture.setText(QStringLiteral("GPSLatitude"), QStringLiteral("secret-place"));
        const QString path = dir.filePath(QStringLiteral("me.png"));
        QVERIFY(picture.save(path));
        QVERIFY(QFile(path).open(QIODevice::ReadOnly));

        QString why;
        const auto prepared = ProfileEditor::prepareImage(path, QStringLiteral("avatar"), 1024, &why);
        QVERIFY(prepared.has_value());
        QCOMPARE(prepared->mimeType, QStringLiteral("image/jpeg"));
        QCOMPARE(prepared->filename, QStringLiteral("avatar.jpg"));
        QVERIFY(!prepared->data.contains("secret-place"));
        const QImage back = QImage::fromData(prepared->data);
        QCOMPARE(back.width(), 1024);
        QCOMPARE(back.height(), 512);
        QVERIFY(!ProfileEditor::prepareImage(dir.filePath(QStringLiteral("none.png")),
                                             QStringLiteral("x"), 10, &why));
        QVERIFY(!why.isEmpty());

        ProfileEditor* editor = session_->profileEditor();
        editor->begin();
        QTRY_VERIFY(!editor->loading());
        QVERIFY(editor->pickHeader(QUrl::fromLocalFile(path)));
        QCOMPARE(editor->headerUrl(), QUrl::fromLocalFile(path).toString());
        QSignalSpy saved(editor, &ProfileEditor::saved);
        editor->save();
        QTRY_COMPARE(saved.count(), 1);
        const auto parts = server_->lastProfileUpdate();
        QCOMPARE(parts.value(QStringLiteral("header@type")), QByteArray("image/jpeg"));
        QVERIFY(!parts.value(QStringLiteral("header")).contains("secret-place"));
        QCOMPARE(editor->headerUrl(), QStringLiteral("https://cloud.example/new-header.png"));

        editor->removeHeader();
        QTRY_COMPARE(requests("DELETE", QStringLiteral("/api/v1/profile/header")).size(), 1);
        QTRY_VERIFY(editor->headerUrl().isEmpty());
    }

    void aSavedNameIsTheAccountsNameEverywhere()
    {
        seedTwo();
        start();
        ProfileEditor* editor = session_->profileEditor();
        editor->begin();
        QTRY_VERIFY(!editor->loading());
        editor->setDisplayName(QStringLiteral("Alice B."));
        editor->save();
        QTRY_COMPARE(session_->displayName(), QStringLiteral("Alice B."));
        QCOMPARE(session_->accounts()->data(session_->accounts()->index(0),
                                            AccountsModel::DisplayNameRole).toString(),
                 QStringLiteral("Alice B."));
    }
};

QTEST_MAIN(TestAccounts)
#include "tst_Accounts.moc"
