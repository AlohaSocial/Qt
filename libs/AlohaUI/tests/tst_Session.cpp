// SPDX-License-Identifier: GPL-3.0-or-later
// The session against MockServer: post actions by status id from every list
// (05 §4, 08 §8 rule 5), Settings → Reading → Ask before boosting, link
// routing (05 §5, 09 §6), the Post menu (05 §9), revoking on sign-out and
// treating a 401 as an expired sign-in (03 §4, §5).
//
// Nothing here touches the person's keychain, settings or cache: the
// credential store is an in-memory one, QSettings writes to a temporary
// directory, and QStandardPaths is in test mode.

#include <QTest>
#include <QClipboard>
#include <QGuiApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QUrlQuery>

#include "aloha/design/DesignTokens.h"
#include "aloha/network/OAuthFlow.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/ActionTable.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/platform/MenuBar.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/EditHistoryModel.h"
#include "aloha/ui/MediaActions.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

const QString kToken = QStringLiteral("mock-access-token");
const QString kHost = QStringLiteral("cloud.example");

}  // namespace

class TestSession : public QObject {
    Q_OBJECT

private:
    QTemporaryDir settingsDir_;
    std::unique_ptr<platform::MemoryCredentialStore> credentials_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<TimelineModel> timeline_;
    std::unique_ptr<ThreadModel> thread_;
    std::unique_ptr<ComposerController> composer_;
    std::unique_ptr<NotificationModel> notifications_;
    std::unique_ptr<SessionController> session_;
    QList<QUrl> opened_;
    QString accountId_;

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const QString& suffix : {QString(), QStringLiteral("-wal"),
                                      QStringLiteral("-shm")}) {
            QFile::remove(path + suffix);
        }
    }

    /// A signed-in account on the mock server, as a previous run left it.
    void seedAccount(bool withToken = true, bool nextcloud = false)
    {
        store::Database db(store::Database::defaultFilePath());
        QVERIFY(db.open());
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = kHost;
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = QStringLiteral("alice@cloud.example");
        a.displayName = QStringLiteral("alice");
        a.serverAccountId = QStringLiteral("1");
        a.capabilities.apiBase = a.apiBase;
        if (nextcloud) a.capabilities.softwareName = QStringLiteral("nextcloud social");
        a.capabilities.onlyVideoFilter = true;
        accountId_ = accounts.upsert(a);
        QVERIFY(!accountId_.isEmpty());
        if (withToken) {
            credentials_->store(
                QString::fromLatin1(platform::CredentialStore::kTokenService),
                accountId_, kToken);
        }
        network::ClientRegistration registration;
        registration.clientId = QStringLiteral("mock-client-id");
        registration.clientSecret = QStringLiteral("mock-client-secret");
        registration.redirectUri = QStringLiteral("http://127.0.0.1:41337/oauth-callback");
        credentials_->store(
            QString::fromLatin1(platform::CredentialStore::kClientService), kHost,
            QString::fromUtf8(QJsonDocument(registration.toJson()).toJson()));
        QSettings().setValue(QStringLiteral("session/lastAccountId"), accountId_);
    }

    void start()
    {
        timeline_ = std::make_unique<TimelineModel>();
        thread_ = std::make_unique<ThreadModel>();
        composer_ = std::make_unique<ComposerController>();
        notifications_ = std::make_unique<NotificationModel>();
        session_ = std::make_unique<SessionController>(
            timeline_.get(), thread_.get(), composer_.get(), notifications_.get(),
            nullptr, server_.get());
        session_->setExternalUrlOpener([this](const QUrl& url) { opened_.append(url); });
    }

    /// Signed in, Home loaded.
    void startSignedIn()
    {
        seedAccount();
        start();
        QVERIFY(session_->signedIn());
        QTRY_COMPARE(timeline_->rowCount(), 20);
    }

    [[nodiscard]] int posts(const QString& suffix) const
    {
        return static_cast<int>(server_->requestsTo("POST", suffix).size());
    }
    [[nodiscard]] int gets(const QString& suffix) const
    {
        return static_cast<int>(server_->requestsTo("GET", suffix).size());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaSession"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        opened_.clear();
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

    void showingNumbersWaitsForTheServerAndRecoversTheCachedRows()
    {
        const QString counts = QStringLiteral("/api/v1/social/counts");
        server_->setSocial(QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), true}});
        // Hold the original GET (hide=true) and the user's subsequent PATCH
        // response independently from the timeline. Release GET first.
        server_->setSilent(counts);
        seedAccount(true, true);
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        const QString id = timeline_->statusIdAt(0);
        QVERIFY(timeline_->statusById(id).has_value());
        QCOMPARE(timeline_->statusById(id)->favouritesCount, 0);
        auto* prefs = session_->settings();
        QVERIFY(!prefs->showCounts());
        const auto before = timeline_->statusById(id);
        auto* profile = session_->profile()->timeline();
        profile->setStatuses({*before});
        thread_->setThread(*before, {}, {});
        const int homeRequests = gets(QStringLiteral("/api/v1/timelines/home"));
        prefs->setShowCounts(true);
        QVERIFY(prefs->showCounts());
        QVERIFY(!session_->statusCountsReady(id));
        session_->requestStatusCounts(id);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/") + id), 0);
        QTRY_COMPARE(server_->requestsTo("PATCH", counts).size(), 1);
        QCOMPARE(QJsonDocument::fromJson(server_->requestsTo("PATCH", counts).front().body).object(),
                 (QJsonObject{{QStringLiteral("hide"), false}}));
        server_->setSilent({});
        const auto request = [&] {
            session_->requestStatusCounts(id);
            return session_->statusCountsReady(id);
        };
        QTRY_VERIFY(request());
        QVERIFY(prefs->showCounts());
        QCOMPARE(timeline_->statusById(id)->favouritesCount, id.toInt() % 11);
        QCOMPARE(profile->statusById(id)->favouritesCount, id.toInt() % 11);
        QCOMPARE(thread_->focusedStatus()->favouritesCount, id.toInt() % 11);
        QCOMPARE(timeline_->statusById(id)->content, before->content);
        QCOMPARE(gets(QStringLiteral("/api/v1/timelines/home")), homeRequests);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/") + id), 1);
        session_->requestStatusCounts(id);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/") + id), 1);
        QCOMPARE(QSettings().value(QStringLiteral("accounts/%1/showCounts").arg(accountId_)).toBool(), true);
    }

    void anOlderServerKeepsTheNumbersSettingOnThisDevice()
    {
        const QString route = QStringLiteral("/api/v1/social/counts");
        server_->answerNext("GET", route, 404);
        seedAccount(true, true);
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        QTRY_VERIFY(session_->statusCountsReady(timeline_->statusIdAt(0)));
        session_->settings()->setShowCounts(true);
        QVERIFY(session_->settings()->showCounts());
        QVERIFY(QSettings().value(QStringLiteral("accounts/%1/showCounts").arg(accountId_)).toBool());
        QCOMPARE(server_->requestsTo("PATCH", route).size(), 0);
    }

    void failedOrRapidCountsEditsReconcileWithoutLosingTheLatestChoice()
    {
        const QString route = QStringLiteral("/api/v1/social/counts");
        server_->setSocial(QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), true}});
        seedAccount(true, true);
        start();
        QTRY_COMPARE(timeline_->rowCount(), 20);
        auto* prefs = session_->settings();
        QSignalSpy toast(session_.get(), &SessionController::toast);
        server_->answerNext("PATCH", route, 500, R"({"error":"Saving failed"})");
        prefs->setShowCounts(true);
        QVERIFY(prefs->showCounts());
        QTRY_VERIFY(!prefs->showCounts());
        QTRY_VERIFY(!toast.isEmpty());
        QCOMPARE(toast.last().at(0).toString(), QStringLiteral("Saving failed"));
        QVERIFY(!QSettings().value(QStringLiteral("accounts/%1/showCounts").arg(accountId_)).toBool());
        // The first write is waiting. The second choice must be sent only
        // when the first reply arrives, not race it at the server.
        server_->setSilent(route);
        prefs->setShowCounts(true);
        prefs->setShowCounts(false);
        QTRY_COMPARE(server_->requestsTo("PATCH", route).size(), 2);
        QVERIFY(!prefs->showCounts());
        server_->setSilent({});
        QTRY_COMPARE(server_->requestsTo("PATCH", route).size(), 3);
        QTRY_VERIFY(server_->social(QStringLiteral("counts")).toObject().value(u"hide").toBool());
        QVERIFY(!prefs->showCounts());
    }

    // ---- G28: bookmarks reach the server --------------------------------

    void aBookmarkReachesTheServerAndBack()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(0);
        session_->toggleBookmark(id);
        QCOMPARE(timeline_->interaction(id, TimelineModel::Interaction::Bookmark), true);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/bookmark").arg(id)), 1);

        session_->toggleBookmark(id);
        QCOMPARE(timeline_->interaction(id, TimelineModel::Interaction::Bookmark), false);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/unbookmark").arg(id)), 1);
    }

    // ---- G27: Catch up ---------------------------------------------------

    void catchUpGathersMyFeedByPersonAndKind()
    {
        startSignedIn();
        const QVariantMap all = session_->catchUp(QStringLiteral("newest"), {}, {});
        const int total = all.value(QStringLiteral("total")).toInt();
        QVERIFY(total > 0);
        QCOMPARE(all.value(QStringLiteral("shown")).toInt(), total);
        QCOMPARE(session_->catchUpModel()->rowCount(), total);
        int counted = 0;
        const QVariantList people = all.value(QStringLiteral("people")).toList();
        for (const QVariant& p : people) {
            counted += p.toMap().value(QStringLiteral("count")).toInt();
        }
        QCOMPARE(counted, total);

        // One person: only theirs.
        const QString someone = people.front().toMap().value(QStringLiteral("id")).toString();
        const QVariantMap theirs = session_->catchUp(QStringLiteral("newest"), someone, {});
        QCOMPARE(theirs.value(QStringLiteral("shown")).toInt(),
                 people.front().toMap().value(QStringLiteral("count")).toInt());

        // Most replies first.
        session_->catchUp(QStringLiteral("replies"), {}, {});
        TimelineModel* model = session_->catchUpModel();
        for (int row = 1; row < model->rowCount(); ++row) {
            QVERIFY(model->data(model->index(row - 1), TimelineModel::RepliesCountRole).toInt()
                    >= model->data(model->index(row), TimelineModel::RepliesCountRole).toInt());
        }

        // A kind that is not there: nothing, and the total still says how many came.
        const QVariantMap videos = session_->catchUp(QStringLiteral("newest"), {}, QStringLiteral("video"));
        QCOMPARE(videos.value(QStringLiteral("total")).toInt(), total);
        QCOMPARE(videos.value(QStringLiteral("shown")).toInt(), session_->catchUpModel()->rowCount());
    }

    // ---- G26: pinned hashtag groups ---------------------------------------

    void aPinnedHashtagGroupAsksForAnyAllNoneAndLocal()
    {
        startSignedIn();
        session_->showPinned(QVariantMap{{QStringLiteral("kind"), QStringLiteral("tag")},
                                         {QStringLiteral("id"), QStringLiteral("#photography")},
                                         {QStringLiteral("title"), QStringLiteral("Photos")},
                                         {QStringLiteral("any"), QStringList{QStringLiteral("film"), QStringLiteral("#analog")}},
                                         {QStringLiteral("all"), QStringList{QStringLiteral("bw")}},
                                         {QStringLiteral("none"), QStringList{QStringLiteral("ai")}},
                                         {QStringLiteral("local"), true}});
        QTRY_COMPARE(server_->requestsTo("GET", QStringLiteral("/api/v1/timelines/tag/photography")).size(), 1);
        const QUrlQuery query(server_->requestsTo("GET", QStringLiteral("/api/v1/timelines/tag/photography")).front().url);
        QCOMPARE(query.allQueryItemValues(QStringLiteral("any[]")),
                 (QStringList{QStringLiteral("film"), QStringLiteral("analog")}));
        QCOMPARE(query.allQueryItemValues(QStringLiteral("all[]")), QStringList{QStringLiteral("bw")});
        QCOMPARE(query.allQueryItemValues(QStringLiteral("none[]")), QStringList{QStringLiteral("ai")});
        QCOMPARE(query.queryItemValue(QStringLiteral("local")), QStringLiteral("true"));
        QCOMPARE(session_->pinnedFeed()->title(), QStringLiteral("Photos"));
    }

    // ---- G39: a post as a card ---------------------------------------------

    void aPostBecomesACard()
    {
        startSignedIn();
        const QVariantMap card = session_->statusCard(timeline_->statusIdAt(0));
        QVERIFY(!card.value(QStringLiteral("author")).toString().isEmpty());
        QVERIFY(card.value(QStringLiteral("handle")).toString().startsWith(u'@'));
        QVERIFY(!card.value(QStringLiteral("date")).toString().isEmpty());
        QVERIFY(session_->statusCard(QStringLiteral("no-such-post")).isEmpty());
    }

    // ---- G29: every list acts on its own post ---------------------------

    void aSavedFeedLikesItsOwnPost()
    {
        startSignedIn();
        session_->saved()->showFavourites();
        TimelineModel* saved = session_->saved()->model();
        QTRY_VERIFY(saved->rowCount() > 0);
        const QString id = saved->statusIdAt(2);
        QCOMPARE(id, QStringLiteral("303"));   // the favourites page, not Home's row 2

        session_->toggleFavourite(id);
        QVERIFY(saved->isFavouritedAt(2));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/303/favourite")), 1);
        QVERIFY(!timeline_->isFavouritedAt(2));
    }

    void aProfileBoostsItsOwnPost()
    {
        startSignedIn();
        session_->openProfile(QStringLiteral("1"));
        TimelineModel* profile = session_->profile()->timeline();
        // G59 — the two pinned posts come first, then the account's own.
        QTRY_VERIFY(profile->rowCount() > 2);
        QCOMPARE(profile->statusIdAt(0), QStringLiteral("450"));
        const QString id = profile->statusIdAt(2);
        QCOMPARE(id, QStringLiteral("401"));

        session_->toggleBoost(id);
        QVERIFY(profile->isRebloggedAt(2));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/401/reblog")), 1);
    }

    void searchResultsBookmarkTheirOwnPost()
    {
        startSignedIn();
        session_->search()->setQuery(QStringLiteral("qt"));
        session_->search()->searchNow();
        TimelineModel* results = session_->search()->statuses();
        QTRY_COMPARE(results->rowCount(), 3);
        const QString id = results->statusIdAt(1);
        QCOMPARE(id, QStringLiteral("802"));

        session_->toggleBookmark(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/802/bookmark")), 1);
        QCOMPARE(results->interaction(id, TimelineModel::Interaction::Bookmark), true);
    }

    void shortsActOnTheShortNotOnHome()
    {
        // G21's bug: the rail used the row index against Home's model.
        startSignedIn();
        session_->shorts()->refresh();
        TimelineModel* shorts = session_->shorts()->model();
        QTRY_VERIFY(shorts->rowCount() > 3);
        const QString id = shorts->statusIdAt(3);
        QVERIFY(id.toInt() > 500);

        session_->toggleFavourite(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/favourite").arg(id)), 1);
        QVERIFY(shorts->isFavouritedAt(3));
        QVERIFY(!timeline_->isFavouritedAt(3));
        QCOMPARE(posts(QStringLiteral("/statuses/%1/favourite")
                           .arg(timeline_->statusIdAt(3))), 0);
    }

    void aTrendingPostCanBeActedOnEvenBeforeItIsOpened()
    {
        startSignedIn();
        auto status = timeline_->statusById(timeline_->statusIdAt(0));
        QVERIFY(status.has_value());
        status->id = QStringLiteral("9090");
        status->favourited = false;
        auto* trending = session_->search()->trendingStatuses();
        trending->setStatuses({*status});
        session_->toggleFavourite(status->id);
        QVERIFY(trending->isFavouritedAt(0));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/9090/favourite")), 1);
    }

    void aPostIsUpdatedInEveryListShowingIt()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(4);
        auto* trending = session_->search()->trendingStatuses();
        const auto status = timeline_->statusById(id);
        QVERIFY(status.has_value());
        trending->setStatuses({*status});
        session_->openThread(id);
        QTRY_COMPARE(thread_->focusedStatusId(), id);

        session_->toggleFavourite(id);
        QVERIFY(timeline_->isFavouritedAt(4));
        QCOMPARE(thread_->focusedStatus()->favourited, true);
        QVERIFY(trending->isFavouritedAt(0));
        session_->toggleBookmark(id);
        QCOMPARE(trending->interaction(id, TimelineModel::Interaction::Bookmark), true);
    }

    void aClosedThreadStaysClosed()
    {
        // Back while the context is still loading must not bring it back.
        startSignedIn();
        session_->openThread(timeline_->statusIdAt(2));
        QVERIFY(!thread_->focusedStatusId().isEmpty());   // painted from cache
        session_->closeThread();
        QTest::qWait(50);
        QVERIFY(thread_->focusedStatusId().isEmpty());
        QCOMPARE(thread_->rowCount(), 0);
    }

    void aFailedActionIsPutBackAndSaysWhy()
    {
        startSignedIn();
        server_->setFailStatusActions(true);
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        const QString id = timeline_->statusIdAt(0);
        const QString before =
            timeline_->data(timeline_->index(0), TimelineModel::FavouritesCountRole).toString();

        session_->toggleFavourite(id);
        QVERIFY(timeline_->isFavouritedAt(0));          // optimistic
        QTRY_VERIFY(!timeline_->isFavouritedAt(0));     // reverted
        QCOMPARE(timeline_->data(timeline_->index(0),
                                 TimelineModel::FavouritesCountRole).toString(),
                 before);
        QVERIFY(!toasts.isEmpty());
        QVERIFY(toasts.last().at(0).toString().startsWith(QStringLiteral("Couldn't favorite")));
    }

    void aGuestIsAskedToSignInAndNothingChanges()
    {
        start();   // nobody signed in, sample data only
        timeline_->setStatuses({});
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        session_->toggleFavourite(QStringLiteral("1"));   // nothing holds it
        QCOMPARE(toasts.count(), 0);
        QCOMPARE(server_->requests().size(), 0);
    }

    // ---- G80: Ask before boosting ---------------------------------------

    void boostingAsksFirstWhenTheSettingSaysSo()
    {
        startSignedIn();
        session_->settings()->setConfirmBeforeBoosting(true);
        QSignalSpy asked(session_.get(), &SessionController::boostConfirmationRequested);
        const QString id = timeline_->statusIdAt(0);

        session_->toggleBoost(id);
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked.first().at(0).toString(), id);
        QVERIFY(!timeline_->isRebloggedAt(0));
        QTest::qWait(20);
        QCOMPARE(posts(QStringLiteral("/statuses/%1/reblog").arg(id)), 0);

        session_->confirmBoost(id);
        QVERIFY(timeline_->isRebloggedAt(0));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/reblog").arg(id)), 1);

        // Taking a boost back never asks.
        session_->toggleBoost(id);
        QCOMPARE(asked.count(), 1);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/unreblog").arg(id)), 1);
    }

    void boostingDoesNotAskByDefault()
    {
        startSignedIn();
        QSignalSpy asked(session_.get(), &SessionController::boostConfirmationRequested);
        const QString id = timeline_->statusIdAt(0);
        session_->toggleBoost(id);
        QCOMPARE(asked.count(), 0);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/reblog").arg(id)), 1);
    }

    // ---- G80: Colour scheme ---------------------------------------------

    void theColourSchemeReachesTheTokens()
    {
        design::DesignTokens tokens;
        SettingsController settings(&tokens);
        settings.setSystemColourScheme(Qt::ColorScheme::Light);

        settings.setColourScheme(QStringLiteral("dark"));
        QVERIFY(tokens.dark());
        QVERIFY(settings.dark());
        settings.setColourScheme(QStringLiteral("light"));
        QVERIFY(!tokens.dark());

        // "Follow the system" follows it while the app is open, both ways.
        settings.setColourScheme(QStringLiteral("system"));
        QVERIFY(!tokens.dark());
        settings.setSystemColourScheme(Qt::ColorScheme::Dark);
        QVERIFY(tokens.dark());
        settings.setSystemColourScheme(Qt::ColorScheme::Light);
        QVERIFY(!tokens.dark());

        // A chosen scheme ignores the system.
        settings.setColourScheme(QStringLiteral("light"));
        settings.setSystemColourScheme(Qt::ColorScheme::Dark);
        QVERIFY(!tokens.dark());
    }

    void theChosenSchemeIsAppliedAtLaunch()
    {
        QSettings().setValue(QStringLiteral("appearance/colourScheme"), QStringLiteral("dark"));
        design::DesignTokens tokens;
        SettingsController settings(&tokens);
        QVERIFY(tokens.dark());
    }

    // ---- G07: links ------------------------------------------------------

    void aWebLinkOpensInTheBrowser()
    {
        startSignedIn();
        server_->clearLog();
        session_->openUrl(QStringLiteral("https://www.example.org/article"));
        QCOMPARE(opened_.size(), 1);
        QCOMPARE(opened_.front(), QUrl(QStringLiteral("https://www.example.org/article")));
        QCOMPARE(gets(QStringLiteral("/api/v2/search")), 0);
    }

    void aPostLinkIsResolvedAndOpensItsThread()
    {
        startSignedIn();
        const QString link = QStringLiteral("https://other.example/@bob/12");
        session_->openUrl(link);
        QTRY_COMPARE(thread_->focusedStatusId(), QStringLiteral("912"));
        QVERIFY(opened_.isEmpty());
        const auto searches = server_->requestsTo("GET", QStringLiteral("/api/v2/search"));
        QCOMPARE(searches.size(), 1);
        const QUrlQuery query(searches.front().url);
        QCOMPARE(query.queryItemValue(QStringLiteral("resolve")), QStringLiteral("true"));
        QCOMPARE(query.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded), link);
    }

    void aProfileLinkIsResolvedAndOpensTheProfile()
    {
        startSignedIn();
        session_->openUrl(QStringLiteral("https://other.example/@bob"));
        QTRY_VERIFY(session_->profile()->open());
        QTRY_COMPARE(session_->profile()->accountId(), QStringLiteral("77"));
        QVERIFY(opened_.isEmpty());
    }

    void aLinkTheServerCannotPlaceFallsBackToTheBrowser()
    {
        startSignedIn();
        const QUrl link(QStringLiteral("https://other.example/notice/AbC123"));
        session_->openUrl(link.toString());
        QTRY_COMPARE(opened_.size(), 1);
        QCOMPARE(opened_.front(), link);
        QVERIFY(thread_->focusedStatusId().isEmpty());
    }

    void aGuestsLinksGoStraightToTheBrowser()
    {
        start();
        session_->openUrl(QStringLiteral("https://other.example/@bob/12"));
        QCOMPARE(opened_.size(), 1);
        QCOMPARE(server_->requests().size(), 0);
    }

    void aTagPageOnTheOwnServerOpensTheTag()
    {
        startSignedIn();
        session_->openUrl(QStringLiteral("https://cloud.example/tags/qt"));
        QVERIFY(opened_.isEmpty());
        QVERIFY(session_->saved()->open());
        QCOMPARE(session_->saved()->title(), QStringLiteral("#qt"));

        // Another site's /tags/ page is that site's, not a hashtag.
        session_->openUrl(QStringLiteral("https://blog.example/tags/qt"));
        QCOMPARE(opened_.size(), 1);
    }

    void aMentionInAPostOpensTheProfile()
    {
        startSignedIn();
        session_->activateLink(QStringLiteral("bob@other.example"), QStringLiteral("mention"));
        QTRY_VERIFY(session_->profile()->open());
        QVERIFY(opened_.isEmpty());
    }

    void openLinkTakesAHandleOrAnAddress()
    {
        startSignedIn();
        QSignalSpy ok(session_.get(), &SessionController::addressOpened);
        QSignalSpy failed(session_.get(), &SessionController::addressFailed);

        session_->openAddress(QStringLiteral("other.example/@bob/7"));
        QTRY_COMPARE(ok.count(), 1);
        QTRY_COMPARE(thread_->focusedStatusId(), QStringLiteral("907"));

        session_->openAddress(QStringLiteral("@bob@other.example"));
        QCOMPARE(ok.count(), 2);
        QVERIFY(session_->profile()->open());

        session_->openAddress(QStringLiteral("https://other.example/about"));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(opened_.isEmpty());   // Open Link… never falls back to a browser
    }

    // ---- G01: the Post menu acts on the open post -----------------------

    void thePostMenuActsOnThePostTheKeysAreOn()
    {
        startSignedIn();
        QVERIFY(!session_->actionEnabled(QStringLiteral("post.open")));
        const QString id = timeline_->statusIdAt(3);
        session_->selectPost(id);
        QVERIFY(session_->actionEnabled(QStringLiteral("post.open")));
        QVERIFY(session_->performAction(QStringLiteral("post.bookmark")));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/bookmark").arg(id)), 1);
        QVERIFY(session_->performAction(QStringLiteral("post.open")));
        QTRY_COMPARE(thread_->focusedStatusId(), id);
        QVERIFY(!session_->actionEnabled(QStringLiteral("post.open")));   // it is open

        // Another one opened by a click is the one the menu is for.
        const QString other = timeline_->statusIdAt(5);
        session_->openThread(other);
        QTRY_COMPARE(thread_->focusedStatusId(), other);
        QVERIFY(session_->performAction(QStringLiteral("post.bookmark")));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/bookmark").arg(other)), 1);
        session_->closeThread();
        QVERIFY(!session_->actionEnabled(QStringLiteral("post.bookmark")));
    }

    void thePostMenuActsOnTheOpenThread()
    {
        startSignedIn();
        QVERIFY(!session_->actionEnabled(QStringLiteral("post.favourite")));
        QVERIFY(session_->performAction(QStringLiteral("post.favourite")));   // ours, no-op
        QTest::qWait(20);
        QCOMPARE(server_->requestsTo("POST", QStringLiteral("/favourite")).size(), 0);

        const QString id = timeline_->statusIdAt(6);
        session_->openThread(id);
        QTRY_COMPARE(thread_->focusedStatusId(), id);
        QVERIFY(session_->actionEnabled(QStringLiteral("post.favourite")));
        QVERIFY(session_->actionEnabled(QStringLiteral("view.back")));
        QVERIFY(session_->performAction(QStringLiteral("post.favourite")));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/favourite").arg(id)), 1);
        QVERIFY(session_->performAction(QStringLiteral("post.bookmark")));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/bookmark").arg(id)), 1);

        QVERIFY(session_->performAction(QStringLiteral("post.openInBrowser")));
        QCOMPARE(opened_.size(), 1);
        QCOMPARE(opened_.front().toString(), QStringLiteral("https://cloud.example/@alice/7"));

        QSignalSpy compose(session_.get(), &SessionController::composeRequested);
        QVERIFY(session_->performAction(QStringLiteral("post.reply")));
        QCOMPARE(compose.count(), 1);
        QVERIFY(composer_->replying());

        // The shell's own items are left to the shell.
        QVERIFY(!session_->performAction(QStringLiteral("view.sidebar")));
    }

    void everyVisibleMenuItemHasAHandler()
    {
        // 05 §9 — an item in a menu does something. Each visible id is
        // handled by the session (Post menu, My Profile), by MenuBar itself
        // (editing, the window, quitting) or by Main.qml's runAction — the
        // list below is that switch, and must be kept with it.
        const QStringList shell{
            QStringLiteral("file.newPost"), QStringLiteral("file.openLink"),
            QStringLiteral("file.drafts"), QStringLiteral("file.scheduled"),
            QStringLiteral("help.shortcuts"), QStringLiteral("help.palette"),
            QStringLiteral("help.aboutServer"), QStringLiteral("help.issue"),
            QStringLiteral("app.about"), QStringLiteral("file.newWindow"),
            QStringLiteral("view.columns"), QStringLiteral("view.trends"), QStringLiteral("window.mini"), QStringLiteral("view.focus"), QStringLiteral("view.catchUp"),
            QStringLiteral("edit.find"), QStringLiteral("app.settings"),
            QStringLiteral("view.home"), QStringLiteral("view.notifications"),
            QStringLiteral("view.audio"),
            QStringLiteral("view.photos"), QStringLiteral("view.video"),
            QStringLiteral("view.shorts"), QStringLiteral("view.news"),
            QStringLiteral("view.refresh"), QStringLiteral("view.sidebar"),
            QStringLiteral("view.back"),
            QStringLiteral("account.requests"), QStringLiteral("account.signOut")};
        const QStringList standard{
            QStringLiteral("edit.undo"), QStringLiteral("edit.redo"),
            QStringLiteral("edit.cut"), QStringLiteral("edit.copy"),
            QStringLiteral("edit.paste"), QStringLiteral("edit.selectAll"),
            QStringLiteral("file.close"), QStringLiteral("window.minimise"),
            QStringLiteral("window.zoom"), QStringLiteral("app.quit")};
        start();
        for (const platform::ActionSpec& spec : platform::ActionTable::visible()) {
            const bool session = spec.id.startsWith(QLatin1String("post."))
                              || spec.id == QLatin1String("account.profile")
                              || spec.id == QLatin1String("account.add");
            QVERIFY2(session || shell.contains(spec.id) || standard.contains(spec.id),
                     qPrintable(spec.id));
            if (session) {
                QVERIFY2(session_->performAction(spec.id), qPrintable(spec.id));
            }
        }
    }

    void everyMenuItemIsShown()
    {
        for (const platform::ActionSpec& spec : platform::ActionTable::all()) {
            QVERIFY2(!spec.hidden, qPrintable(spec.id));
        }
        // G02, G03, G85 — Help: Keyboard Shortcuts, Go to…, About This
        // Server, Report an Issue, About Aloha Social.
        QVERIFY(platform::ActionTable::menus().contains(QStringLiteral("Help")));
        QCOMPARE(platform::ActionTable::forMenu(QStringLiteral("Help")).size(), 5);
    }

    /// The sidebar's order, each page on the key it has always had.
    void theViewMenuFollowsTheSidebar()
    {
        QStringList pages;
        for (const platform::ActionSpec& spec : platform::ActionTable::forMenu(QStringLiteral("View")).first(7)) {
            pages.append(spec.id + u' ' + spec.shortcut.toString(QKeySequence::PortableText));
        }
        QCOMPARE(pages, (QStringList{QStringLiteral("view.home Ctrl+1"), QStringLiteral("view.photos Ctrl+2"),
                                     QStringLiteral("view.video Ctrl+3"), QStringLiteral("view.shorts Ctrl+4"),
                                     QStringLiteral("view.audio Ctrl+6"), QStringLiteral("view.news Ctrl+5"),
                                     QStringLiteral("view.notifications Ctrl+0")}));
    }

    void aDisabledMenuItemDoesNothing()
    {
        platform::MenuBar bar;
        bar.build();
        QSignalSpy fired(&bar, &platform::MenuBar::triggered);
        bar.setEnabled(QStringLiteral("post.reply"), false);
        bar.trigger(QStringLiteral("post.reply"));
        QCOMPARE(fired.count(), 0);
        bar.setEnabled(QStringLiteral("post.reply"), true);
        bar.trigger(QStringLiteral("post.reply"));
        QCOMPARE(fired.count(), 1);

        // The in-window bar reads the same state and the same words.
        bool found = false;
        for (const QVariant& v : bar.entries(QStringLiteral("Post"))) {
            const QVariantMap entry = v.toMap();
            if (entry.value(QStringLiteral("id")).toString() == QLatin1String("post.favourite")) {
                found = true;
                QCOMPARE(entry.value(QStringLiteral("title")).toString(), QStringLiteral("Favorite"));
            }
        }
        QVERIFY(found);
    }

    void menuItemsFollowTheSessionsState()
    {
        start();   // a guest
        QVERIFY(!session_->actionEnabled(QStringLiteral("file.newPost")));
        QVERIFY(!session_->actionEnabled(QStringLiteral("account.signOut")));
        QVERIFY(!session_->actionEnabled(QStringLiteral("view.notifications")));
        QVERIFY(session_->actionEnabled(QStringLiteral("view.sidebar")));
        QVERIFY(!session_->actionEnabled(QStringLiteral("view.back")));   // nothing open
    }

    void myProfileOpensTheReadersOwnProfile()
    {
        startSignedIn();
        QVERIFY(session_->performAction(QStringLiteral("account.profile")));
        QTRY_VERIFY(session_->profile()->open());
        QTRY_COMPARE(session_->profile()->accountId(), QStringLiteral("1"));
    }

    // ---- G90: sign-out revokes, a 401 expires ---------------------------

    void signingOutRevokesTheToken()
    {
        startSignedIn();
        session_->signOut();
        QVERIFY(!session_->signedIn());
        QTRY_COMPARE(posts(QStringLiteral("/oauth/revoke")), 1);
        const auto revoke = server_->requestsTo("POST", QStringLiteral("/oauth/revoke")).front();
        const QUrlQuery form(QString::fromUtf8(revoke.body));
        QCOMPARE(form.queryItemValue(QStringLiteral("token")), kToken);
        QCOMPARE(form.queryItemValue(QStringLiteral("client_id")),
                 QStringLiteral("mock-client-id"));
        QCOMPARE(form.queryItemValue(QStringLiteral("client_secret")),
                 QStringLiteral("mock-client-secret"));
        // A token being revoked is not also sent as the bearer.
        QVERIFY(revoke.authorization.isEmpty());

        QVERIFY(!credentials_->retrieve(
            QString::fromLatin1(platform::CredentialStore::kTokenService), accountId_));
    }

    void anExpiredTokenKeepsTheAccountAndItsPosts()
    {
        startSignedIn();
        QSignalSpy state(session_.get(), &SessionController::stateChanged);
        server_->setRejectTokens(true);
        session_->refresh();

        QTRY_VERIFY(session_->sessionExpired());
        // 03 §5 — confirmed against verify_credentials before marking.
        QVERIFY(gets(QStringLiteral("/api/v1/accounts/verify_credentials")) >= 1);
        QVERIFY(!session_->signedIn());
        QCOMPARE(session_->handle(), QStringLiteral("alice@cloud.example"));
        QCOMPARE(timeline_->rowCount(), 20);   // nothing was lost

        store::Database db(store::Database::defaultFilePath());
        QVERIFY(db.open());
        store::AccountRepository accounts(db);
        const auto row = accounts.byId(accountId_);
        QVERIFY(row.has_value());
        QVERIFY(row->needsReauthentication);

        // Nothing more is sent as the expired account.
        server_->clearLog();
        session_->refresh();
        QTest::qWait(20);
        QCOMPARE(server_->requests().size(), 0);
    }

    void aMissingTokenAtLaunchShowsTheAccountAsExpired()
    {
        seedAccount(false);
        start();
        QVERIFY(session_->sessionExpired());
        QVERIFY(!session_->signedIn());
        QCOMPARE(session_->timelineName(), QStringLiteral("My Feed"));
        QCOMPARE(server_->requestsTo("GET", QStringLiteral("/api/v1/timelines/home")).size(),
                 0);
    }

    // ---- G30: an interactive thread --------------------------------------

    void theThreadShowsTheTreeAndTheFreshPost()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        QCOMPARE(thread_->statusIdAt(0), QStringLiteral("5"));
        QCOMPARE(thread_->focusedStatusId(), QStringLiteral("7"));
        QCOMPARE(thread_->statusIdAt(2), QStringLiteral("701"));
        QCOMPARE(thread_->statusIdAt(3), QStringLiteral("702"));
        QCOMPARE(thread_->data(thread_->index(3), ThreadModel::IndentRole).toInt(), 1);
        // The opened post is read again: the cached copy has no "via".
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/statuses/7")), 1);
        QTRY_COMPARE(thread_->data(thread_->index(1), TimelineModel::ApplicationRole)
                         .toString(),
                     QStringLiteral("via Aloha Social"));
    }

    void aReplyInTheThreadIsActedOnByItsOwnId()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        session_->toggleFavourite(QStringLiteral("702"));
        QTRY_COMPARE(posts(QStringLiteral("/statuses/702/favourite")), 1);
        QVERIFY(thread_->interaction(QStringLiteral("702"),
                                     TimelineModel::Interaction::Favourite).value_or(false));
        // Links and the menu reach thread rows too: the post is found there.
        session_->openInBrowser(QStringLiteral("703"));
        QCOMPARE(opened_.size(), 1);
        QCOMPARE(opened_.front().toString(), QStringLiteral("https://cloud.example/@alice/703"));
    }

    void aLinkOnlyTheServerUnfurledGetsItsCard()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("12"));
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/statuses/12/card")), 1);
        QTRY_COMPARE(thread_->data(thread_->index(thread_->focusedRow()),
                                   TimelineModel::CardRole).toMap()
                         .value(QStringLiteral("title")).toString(),
                     QStringLiteral("The story"));
        // Home shows the same post, and the same card.
        QTRY_VERIFY(timeline_->data(timeline_->index(timeline_->indexOfStatus(
                                        QStringLiteral("12"))),
                                    TimelineModel::CardRole).isValid());
    }

    void aQuickReplyAddressesEveryoneAndKeepsThePostsPrivacy()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        // 702 is carol's answer to bob; it mentions bob and is followers-only.
        thread_->modifyStatus(QStringLiteral("702"), [](models::Status& st) {
            models::Mention bob;
            bob.id = QStringLiteral("2");
            bob.acct = QStringLiteral("bob@other.example");
            models::Mention me;
            me.id = QStringLiteral("1");
            me.acct = QStringLiteral("alice");
            st.mentions = {bob, me};
            st.visibilityRaw = QStringLiteral("private");
            st.spoilerText = QStringLiteral("spoilers");
        });
        QCOMPARE(session_->quickReplyText(QStringLiteral("702"), QStringLiteral(" Agreed ")),
                 QStringLiteral("@carol@other.example @bob@other.example Agreed"));
        QCOMPARE(session_->quickReplyText(QStringLiteral("702"),
                                          QStringLiteral("@bob@other.example yes")),
                 QStringLiteral("@carol@other.example @bob@other.example yes"));
        const int before = session_->quickReplyRemaining(QStringLiteral("702"), {});
        QCOMPARE(session_->quickReplyRemaining(QStringLiteral("702"), QStringLiteral("abc")),
                 before - 3);

        QSignalSpy sent(session_.get(), &SessionController::quickReplySent);
        session_->sendQuickReply(QStringLiteral("702"), QStringLiteral("Agreed"));
        QTRY_COMPARE(sent.count(), 1);
        const auto request = server_->requestsTo("POST", QStringLiteral("/api/v1/statuses"));
        QCOMPARE(request.size(), 1);
        const QJsonObject body = QJsonDocument::fromJson(request.front().body).object();
        QCOMPARE(body.value(u"in_reply_to_id").toString(), QStringLiteral("702"));
        QCOMPARE(body.value(u"visibility").toString(), QStringLiteral("private"));
        QCOMPARE(body.value(u"spoiler_text").toString(), QStringLiteral("spoilers"));
        QCOMPARE(body.value(u"status").toString(),
                 QStringLiteral("@carol@other.example @bob@other.example Agreed"));
        QVERIFY(!request.front().idempotencyKey.isEmpty());
        // The thread is read again to show the reply.
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/statuses/7/context")), 2);
    }

    void aFailedQuickReplyKeepsItsWordsAndRetriesAsTheSamePost()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        server_->setFailPosting(true);
        QSignalSpy failed(session_.get(), &SessionController::quickReplyFailed);
        session_->sendQuickReply(QStringLiteral("7"), QStringLiteral("hello"));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed.front().at(0).toString().contains(QLatin1String("kept")));
        session_->sendQuickReply(QStringLiteral("7"), QStringLiteral("hello"));
        QTRY_COMPARE(failed.count(), 2);
        const auto attempts = server_->requestsTo("POST", QStringLiteral("/api/v1/statuses"));
        QCOMPARE(attempts.size(), 2);
        QCOMPARE(attempts.at(0).idempotencyKey, attempts.at(1).idempotencyKey);
        session_->sendQuickReply(QStringLiteral("7"), QStringLiteral("hello again"));
        QTRY_COMPARE(failed.count(), 3);
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).at(2)
                    .idempotencyKey != attempts.at(0).idempotencyKey);
    }

    void expandingAQuickReplyOpensTheComposerWithTheWords()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        QSignalSpy compose(session_.get(), &SessionController::composeRequested);
        session_->expandQuickReply(QStringLiteral("701"), QStringLiteral("half a thought"));
        QCOMPARE(compose.count(), 1);
        QVERIFY(composer_->replying());
        QCOMPARE(composer_->body(), QStringLiteral("@bob@other.example half a thought"));
    }

    void aQuotedPostKnownOnlyByIdIsFetchedOnce()
    {
        startSignedIn();
        models::Status quoting = timeline_->statusById(timeline_->statusIdAt(0)).value();
        quoting.quoteOfId = QStringLiteral("14");
        timeline_->replaceStatus(quoting);
        session_->loadQuote(quoting.id);
        session_->loadQuote(quoting.id);
        QTRY_COMPARE(timeline_->data(timeline_->index(0), TimelineModel::QuoteRole).toMap()
                         .value(QStringLiteral("state")).toString(),
                     QStringLiteral("shown"));
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/14")), 1);
    }

    // ---- G31: the full post menu ---------------------------------------

    void ownPostsCanBePinnedAndDeletedOthersCanNot()
    {
        startSignedIn();
        const QString mine = timeline_->statusIdAt(0);   // alice's, the reader's
        QVERIFY(session_->isOwnStatus(mine));
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        QVERIFY(!session_->isOwnStatus(QStringLiteral("701")));   // bob's

        QSignalSpy confirm(session_.get(), &SessionController::deleteConfirmationRequested);
        session_->requestDelete(QStringLiteral("701"));
        QCOMPARE(confirm.count(), 0);
        session_->deleteStatus(QStringLiteral("701"));
        session_->togglePin(QStringLiteral("701"));
        QTest::qWait(20);
        QCOMPARE(server_->requestsTo("DELETE", QStringLiteral("/statuses/701")).size(), 0);
        QCOMPARE(posts(QStringLiteral("/statuses/701/pin")), 0);

        session_->requestDelete(mine);
        QCOMPARE(confirm.count(), 1);
        QCOMPARE(confirm.front().at(0).toString(), mine);
        // Asking is not deleting.
        QCOMPARE(server_->requestsTo("DELETE", QStringLiteral("/statuses/") + mine).size(), 0);
    }

    void aDeletedPostLeavesEveryListAndTheCache()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(3);
        session_->openThread(id);
        QTRY_COMPARE(thread_->focusedStatusId(), id);
        session_->deleteStatus(id);
        QTRY_COMPARE(server_->requestsTo("DELETE", QStringLiteral("/api/v1/statuses/") + id)
                         .size(),
                     1);
        QTRY_COMPARE(timeline_->indexOfStatus(id), -1);
        QCOMPARE(timeline_->rowCount(), 19);
        QVERIFY(thread_->focusedStatusId().isEmpty());   // the thread about it closed

        store::Database db(store::Database::defaultFilePath());
        QVERIFY(db.open());
        store::TimelineRepository repo(db);
        QVERIFY(!repo.status(accountId_, id).has_value());
    }

    void aRefusedDeleteKeepsThePostAndSaysSo()
    {
        startSignedIn();
        server_->setFailStatusActions(true);
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        const QString id = timeline_->statusIdAt(0);
        session_->deleteStatus(id);
        QTRY_VERIFY(!toasts.isEmpty());
        QVERIFY(toasts.last().at(0).toString().contains(QLatin1String("still up")));
        QCOMPARE(timeline_->indexOfStatus(id), 0);
    }

    void pinningAndMutingReachTheServerAndEveryList()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(2);
        session_->togglePin(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/pin").arg(id)), 1);
        QTRY_VERIFY(timeline_->data(timeline_->index(2), TimelineModel::PinnedRole).toBool());
        session_->togglePin(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/unpin").arg(id)), 1);
        QTRY_VERIFY(!timeline_->data(timeline_->index(2), TimelineModel::PinnedRole).toBool());

        session_->toggleMuteConversation(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/mute").arg(id)), 1);
        QTRY_VERIFY(timeline_->data(timeline_->index(2), TimelineModel::MutedRole).toBool());
        session_->toggleMuteConversation(id);
        QTRY_COMPARE(posts(QStringLiteral("/statuses/%1/unmute").arg(id)), 1);
        QTRY_VERIFY(!timeline_->data(timeline_->index(2), TimelineModel::MutedRole).toBool());

        server_->setFailStatusActions(true);
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        session_->toggleMuteConversation(id);
        QTRY_VERIFY(!toasts.isEmpty());
        QVERIFY(toasts.last().at(0).toString().startsWith(QLatin1String("Couldn't mute")));
        QVERIFY(!timeline_->data(timeline_->index(2), TimelineModel::MutedRole).toBool());
    }

    void blockingAndMutingAskFirstAndThenClearTheirPosts()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        QSignalSpy confirm(session_.get(),
                           &SessionController::moderationConfirmationRequested);
        session_->requestBlockAuthor(timeline_->statusIdAt(0));   // the reader's own
        QCOMPARE(confirm.count(), 0);
        session_->requestBlockAuthor(QStringLiteral("701"));
        QCOMPARE(confirm.count(), 1);
        QCOMPARE(confirm.front().at(0).toString(), QStringLiteral("block"));
        QCOMPARE(confirm.front().at(1).toString(), QStringLiteral("2"));
        QCOMPARE(confirm.front().at(2).toString(), QStringLiteral("bob"));
        QCOMPARE(posts(QStringLiteral("/accounts/2/block")), 0);   // asking only

        session_->blockAccount(QStringLiteral("2"));
        QTRY_COMPARE(posts(QStringLiteral("/accounts/2/block")), 1);
        QTRY_COMPARE(thread_->indexOfStatus(QStringLiteral("701")), -1);
        QCOMPARE(thread_->focusedStatusId(), QStringLiteral("7"));

        session_->requestMuteAuthor(QStringLiteral("703"));
        QCOMPARE(confirm.last().at(0).toString(), QStringLiteral("mute"));
        session_->muteAccount(QStringLiteral("3"));
        QTRY_COMPARE(posts(QStringLiteral("/accounts/3/mute")), 1);
        const QUrlQuery form(QString::fromUtf8(
            server_->requestsTo("POST", QStringLiteral("/accounts/3/mute")).front().body));
        QCOMPARE(form.queryItemValue(QStringLiteral("notifications")), QStringLiteral("true"));
        QVERIFY(!form.hasQueryItem(QStringLiteral("duration")));   // for good
        QTRY_COMPARE(thread_->indexOfStatus(QStringLiteral("703")), -1);
    }

    void aFailedBlockSaysTheyCanStillReachYou()
    {
        startSignedIn();
        server_->setFailStatusActions(true);
        QSignalSpy toasts(session_.get(), &SessionController::toast);
        session_->blockAccount(QStringLiteral("2"));
        QTRY_VERIFY(!toasts.isEmpty());
        QVERIFY(toasts.last().at(0).toString().contains(QLatin1String("still see")));
    }

    void copyTextCarriesTheWarningAndTheWords()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(1);
        timeline_->modifyStatus(id, [](models::Status& st) {
            st.spoilerText = QStringLiteral("Spoilers");
        });
        session_->copyText(id);
        QCOMPARE(QGuiApplication::clipboard()->text(),
                 QStringLiteral("Spoilers\n\nStatus number 2"));
    }

    void aLinkInThePostOpensInTheBrowserOnlyIfItIsWeb()
    {
        startSignedIn();
        session_->openLinkInBrowser(QStringLiteral("https://news.example/a"));
        session_->openLinkInBrowser(QStringLiteral("javascript:alert(1)"));
        QCOMPARE(opened_.size(), 1);
    }

    void thePostMenuCopiesTextAndDeletesOnlyOwnPosts()
    {
        startSignedIn();
        session_->openThread(QStringLiteral("7"));
        QTRY_COMPARE(thread_->rowCount(), 5);
        QVERIFY(session_->actionEnabled(QStringLiteral("post.copyText")));
        QVERIFY(session_->actionEnabled(QStringLiteral("post.delete")));   // alice's post 7
        QSignalSpy confirm(session_.get(), &SessionController::deleteConfirmationRequested);
        QVERIFY(session_->performAction(QStringLiteral("post.delete")));
        QCOMPARE(confirm.count(), 1);

        thread_->modifyStatus(QStringLiteral("7"), [](models::Status& st) {
            st.account.id = QStringLiteral("2");
        });
        QVERIFY(!session_->actionEnabled(QStringLiteral("post.delete")));
        QVERIFY(session_->performAction(QStringLiteral("post.delete")));
        QCOMPARE(confirm.count(), 1);
    }

    void shareFallsBackToCopyingTheLinkWithoutASheet()
    {
        // Offscreen there is no native window to anchor a sheet to; the web
        // app's fallback applies: the link is copied, and said so.
        MediaActions actions(nullptr);
#if defined(Q_OS_MACOS)
        QVERIFY(actions.canShare());
#else
        QVERIFY(!actions.canShare());
#endif
        actions.share(QUrl(QStringLiteral("https://cloud.example/@alice/1")), nullptr);
        QCOMPARE(QGuiApplication::clipboard()->text(),
                 QStringLiteral("https://cloud.example/@alice/1"));
        QCOMPARE(actions.lastMessage(), QStringLiteral("Link copied"));
    }

    // ---- G37, G38, G36 ----------------------------------------------------

    void theEditHistoryIsReadFromTheServer()
    {
        startSignedIn();
        QSignalSpy requested(session_.get(), &SessionController::editHistoryRequested);
        const QString id = timeline_->statusIdAt(1);
        session_->openEditHistory(id);
        QCOMPARE(requested.count(), 1);
        EditHistoryModel* history = session_->editHistory();
        QVERIFY(history->loading());
        QTRY_COMPARE(history->rowCount(), 3);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/%1/history").arg(id)), 1);
        QCOMPARE(history->data(history->index(2), EditHistoryModel::ContentStyledRole)
                     .toString(),
                 QStringLiteral("The <s>first</s> better words <b>now</b>"));
        QVERIFY(history->emptyText().isEmpty());
    }

    void anUnreadableHistorySaysSoAndCanBeTriedAgain()
    {
        startSignedIn();
        server_->setFailStatusActions(true);
        EditHistoryModel* history = session_->editHistory();
        session_->openEditHistory(timeline_->statusIdAt(1));
        QTRY_VERIFY(!history->error().isEmpty());
        QVERIFY(history->error().startsWith(QLatin1String("Could not load")));
        QVERIFY(history->emptyText().isEmpty());   // the error says it, not both

        server_->setFailStatusActions(false);
        history->reload();
        QTRY_COMPARE(history->rowCount(), 3);
        QVERIFY(history->error().isEmpty());
    }

    void likedByAndBoostedByListThePeople()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(2);
        QSignalSpy requested(session_.get(), &SessionController::interactionsRequested);
        session_->openInteractions(id, QStringLiteral("favourites"));
        QCOMPARE(requested.count(), 1);
        QCOMPARE(session_->interactionsKind(), QStringLiteral("favourites"));
        QTRY_COMPARE(session_->interactions()->rowCount(), 2);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/%1/favourited_by").arg(id)), 1);

        session_->openInteractions(id, QStringLiteral("boosts"));
        QCOMPARE(session_->interactionsKind(), QStringLiteral("boosts"));
        QTRY_COMPARE(session_->interactions()->rowCount(), 1);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/%1/reblogged_by").arg(id)), 1);

        // Asking again for what is open does not fetch it again.
        session_->openInteractions(id, QStringLiteral("boosts"));
        QTest::qWait(20);
        QCOMPARE(gets(QStringLiteral("/api/v1/statuses/%1/reblogged_by").arg(id)), 1);
        QCOMPARE(requested.count(), 3);
    }

    void switchingFromLikesToBoostsDropsTheLateLikes()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(2);
        session_->openInteractions(id, QStringLiteral("favourites"));
        session_->openInteractions(id, QStringLiteral("boosts"));   // before the likes land
        QTest::qWait(50);
        QCOMPARE(session_->interactions()->rowCount(), 1);
    }

    void aPollIsReadAgainInPlace()
    {
        startSignedIn();
        models::Status withPoll = timeline_->statusById(timeline_->statusIdAt(0)).value();
        models::Poll poll;
        poll.id = QStringLiteral("p9");
        poll.votesCount = 1;
        poll.options = {models::PollOption{QStringLiteral("Yes"), 1},
                        models::PollOption{QStringLiteral("No"), 0}};
        withPoll.poll = poll;
        timeline_->replaceStatus(withPoll);
        session_->openThread(withPoll.id);
        QTRY_COMPARE(thread_->focusedStatusId(), withPoll.id);
        thread_->replaceStatus(withPoll);

        session_->refreshPoll(QStringLiteral("p9"));
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/polls/p9")), 1);
        QTRY_COMPARE(timeline_->data(timeline_->index(0), TimelineModel::PollRole).toMap()
                         .value(QStringLiteral("votesCount")).toInt(),
                     5);
        QCOMPARE(thread_->focusedStatus()->poll->votesCount, 5);
    }

    void aGuestIsNeverExpired()
    {
        start();
        server_->setRejectTokens(true);
        QVERIFY(!session_->sessionExpired());
        QCOMPARE(session_->timelineName(), QStringLiteral("Global"));
    }

    // ---- Batch 6: the composer's flows ------------------------------------

    void draftsAreKeptAndReopened()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("Half a thought"));
        composer_->saveDraft();
        QCOMPARE(composer_->drafts().size(), 1);
        const QString id = composer_->draftId();
        QVERIFY(!id.isEmpty());
        composer_->reset();
        QCOMPARE(composer_->body(), QString());
        composer_->openDraft(id);
        QCOMPARE(composer_->body(), QStringLiteral("Half a thought"));
        composer_->discard();
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void anEmptyComposerKeepsNoDraft()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("   "));
        composer_->saveDraft();
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aThreadIsPostedAsAChain()
    {
        startSignedIn();
        server_->clearLog();
        composer_->setBody(QStringLiteral("One"));
        composer_->addThreadPart();
        composer_->setThreadPart(0, QStringLiteral("Two"));
        QSignalSpy posted(composer_.get(), &ComposerController::posted);
        composer_->post();
        QTRY_COMPARE(posted.count(), 1);
        const auto creates = server_->requestsTo("POST", QStringLiteral("/api/v1/statuses"));
        QCOMPARE(creates.size(), 2);
        const QJsonObject first = QJsonDocument::fromJson(creates.at(0).body).object();
        const QJsonObject second = QJsonDocument::fromJson(creates.at(1).body).object();
        QVERIFY(first.value(u"status").toString().endsWith(QStringLiteral("1/2")));
        QVERIFY(second.value(u"status").toString().endsWith(QStringLiteral("2/2")));
        QCOMPARE(second.value(u"in_reply_to_id").toString(), QStringLiteral("9999"));
        // Each part has its own key; a retry of one cannot repeat another.
        QVERIFY(creates.at(0).idempotencyKey != creates.at(1).idempotencyKey);
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aPostWithoutNetworkWaitsInTheOutbox()
    {
        startSignedIn();
        server_->setOffline(true);
        composer_->setBody(QStringLiteral("Written on a train"));
        QSignalSpy queued(composer_.get(), &ComposerController::queued);
        composer_->post();
        QTRY_COMPARE(queued.count(), 1);
        QCOMPARE(composer_->outboxCount(), 1);
        QCOMPARE(composer_->body(), QString());
        server_->setOffline(false);
        server_->clearLog();
        QSignalSpy sent(composer_.get(), &ComposerController::outboxSent);
        composer_->sendOutbox();
        QTRY_COMPARE(sent.count(), 1);
        QCOMPARE(composer_->outboxCount(), 0);
        const auto creates = server_->requestsTo("POST", QStringLiteral("/api/v1/statuses"));
        QCOMPARE(creates.size(), 1);
        QCOMPARE(QJsonDocument::fromJson(creates.at(0).body).object().value(u"status").toString(),
                 QStringLiteral("Written on a train"));
    }

    void anOwnPostIsEditedInPlace()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(0);
        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        session_->editStatus(id);
        QTRY_COMPARE(opened.count(), 1);
        QCOMPARE(composer_->mode(), QStringLiteral("edit"));
        QCOMPARE(composer_->body(), QStringLiteral("Source of %1").arg(id));
        composer_->setBody(QStringLiteral("Better words"));
        QSignalSpy edited(composer_.get(), &ComposerController::edited);
        composer_->post();
        QTRY_COMPARE(edited.count(), 1);
        QCOMPARE(server_->requestsTo("PUT", QStringLiteral("/api/v1/statuses/") + id).size(), 1);
        QCOMPARE(composer_->mode(), QStringLiteral("new"));
        // An edit is not a draft.
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aRedraftDeletesAndOpensWithTheText()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(0);
        const int before = timeline_->rowCount();
        QSignalSpy asked(session_.get(), &SessionController::redraftConfirmationRequested);
        session_->requestRedraft(id);
        QCOMPARE(asked.count(), 1);
        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        session_->redraftStatus(id);
        QTRY_COMPARE(opened.count(), 1);
        QCOMPARE(composer_->body(), QStringLiteral("Source of %1").arg(id));
        QCOMPARE(timeline_->rowCount(), before - 1);
        const auto deletes = server_->requestsTo("DELETE", QStringLiteral("/api/v1/statuses/") + id);
        QCOMPARE(deletes.size(), 1);
        QVERIFY(deletes.at(0).url.query().contains(QStringLiteral("delete_media=false")));
    }

    void suggestionsCompleteTheWord()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("Hello @al"));
        composer_->complete(QStringLiteral("@al"));
        QTRY_VERIFY(!composer_->completions().isEmpty());
        const QVariantMap first = composer_->completions().constFirst().toMap();
        QCOMPARE(first.value(QStringLiteral("insert")).toString(), QStringLiteral("@alice"));
        const int caret = composer_->applyCompletion(QStringLiteral("@al"),
                                                     QStringLiteral("@alice"), 9);
        QCOMPARE(composer_->body(), QStringLiteral("Hello @alice "));
        QCOMPARE(caret, 13);
        composer_->complete(QStringLiteral(":blob"));
        QTRY_COMPARE(composer_->completions().size(), 2);
    }

    void scheduledPostsAreListedAndCancelled()
    {
        startSignedIn();
        composer_->refreshScheduled();
        QTRY_COMPARE(composer_->scheduledPosts().size(), 1);
        server_->clearLog();
        composer_->cancelScheduled(QStringLiteral("s1"));
        QTRY_COMPARE(server_->requestsTo("DELETE", QStringLiteral("/api/v1/scheduled_statuses/s1")).size(), 1);
    }

    void languagesAreNamed()
    {
        const QVariantList list = ComposerController::languages();
        QVERIFY(list.size() > 100);
        bool german = false;
        for (const QVariant& v : list) {
            const QVariantMap m = v.toMap();
            german = german || (m.value(QStringLiteral("code")).toString() == QLatin1String("de")
                                && m.value(QStringLiteral("name")).toString().contains(QStringLiteral("Deutsch")));
        }
        QVERIFY(german);
    }

    // ---- Batch 7: safety and organisation ----------------------------------

    void aFilterFoldsOrHidesMatchingPosts()
    {
        startSignedIn();
        FiltersController* filters = session_->filters();
        QTRY_VERIFY(!filters->loading());
        // Status 3's text, whatever the mock writes, contains "number 3".
        const QString text = timeline_->data(timeline_->index(2), TimelineModel::ContentPlainRole).toString();
        QVERIFY(!text.isEmpty());
        filters->save(QVariantMap{
            {QStringLiteral("title"), QStringLiteral("Numbers")},
            {QStringLiteral("action"), QStringLiteral("warn")},
            {QStringLiteral("contexts"), QStringList{QStringLiteral("home")}},
            {QStringLiteral("keywords"), QVariantList{QVariantMap{{QStringLiteral("keyword"), QStringLiteral("number 3")},
                                                                  {QStringLiteral("wholeWord"), false}}}}});
        QTRY_COMPARE(filters->filters().size(), 1);
        QTRY_COMPARE(timeline_->data(timeline_->index(2), TimelineModel::FilterActionRole).toString(),
                     QStringLiteral("warn"));
        QCOMPARE(timeline_->data(timeline_->index(2), TimelineModel::FilterTitleRole).toString(),
                 QStringLiteral("Numbers"));
        QCOMPARE(timeline_->data(timeline_->index(0), TimelineModel::FilterActionRole).toString(), QString());
        // G79 — one post hidden without a keyword.
        const QString other = timeline_->statusIdAt(0);
        filters->filterPost(QString(), other, QStringLiteral("Just this one"));
        QTRY_COMPARE(timeline_->data(timeline_->index(0), TimelineModel::FilterActionRole).toString(),
                     QStringLiteral("hide"));
    }

    void listsAreEditedAndPeopleAdded()
    {
        startSignedIn();
        ListsModel* lists = session_->lists();
        lists->create(QStringLiteral("Friends"));
        QTRY_COMPARE(lists->rowCount(), 1);
        lists->update(0, QStringLiteral("Close friends"), QStringLiteral("followed"), true);
        QTRY_COMPARE(lists->titleAt(0), QStringLiteral("Close friends"));
        const QString listId = lists->listIdAt(0);
        lists->loadMembership(QStringLiteral("7"));
        lists->setMember(listId, QStringLiteral("7"), true);
        QTRY_COMPARE(lists->membership(), QStringList{listId});
        lists->loadMembers(listId);
        QTRY_COMPARE(lists->members()->rowCount(), 1);
        lists->setMember(listId, QStringLiteral("7"), false);
        QTRY_VERIFY(lists->membership().isEmpty());
    }

    void hashtagsAreFollowed()
    {
        startSignedIn();
        QTRY_COMPARE(session_->followedTags(), QStringList{QStringLiteral("photography")});
        session_->openHashtag(QStringLiteral("#fediverse"));
        QTRY_COMPARE(session_->currentTag().value(QStringLiteral("uses")).toInt(), 12);
        QCOMPARE(session_->currentTag().value(QStringLiteral("following")).toBool(), false);
        session_->followTag(QStringLiteral("fediverse"), true);
        QTRY_VERIFY(session_->followedTags().contains(QStringLiteral("fediverse")));
        QVERIFY(session_->currentTag().value(QStringLiteral("following")).toBool());
    }

    void filteredRequestsAndThePolicy()
    {
        server_->setFilteredRequests(2);
        startSignedIn();
        NotificationPolicyController* policy = session_->notificationPolicy();
        QTRY_VERIFY(policy->available());
        QCOMPARE(policy->pendingCount(), 2);
        QCOMPARE(policy->policy().value(QStringLiteral("for_new_accounts")).toString(),
                 QStringLiteral("filter"));
        policy->setPolicyValue(QStringLiteral("for_new_accounts"), QStringLiteral("accept"));
        QTRY_COMPARE(server_->requestsTo("PATCH", QStringLiteral("/api/v2/notifications/policy")).size(), 1);
        policy->loadRequests();
        QTRY_COMPARE(policy->requests().size(), 2);
        policy->accept(QStringLiteral("q1"));
        QCOMPARE(policy->requests().size(), 1);
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/notifications/requests/q1/accept")).size(), 1);
    }

    void aReportCanAlsoBlock()
    {
        startSignedIn();
        const QString author = QStringLiteral("1");
        ModerationController* moderation = session_->moderation();
        moderation->beginReport(author, QStringLiteral("@alice"), {});
        moderation->setReportAlsoBlock(true);
        moderation->submitReport();
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/accounts/1/block")).size(), 1);
    }

    // ---- Batch 8: search --------------------------------------------------

    void searchScopesRecentsAndLookingFurther()
    {
        startSignedIn();
        SearchController* search = session_->search();
        search->clearRecentSearches();
        server_->clearLog();
        search->setQuery(QStringLiteral("fediverse"));
        search->searchNow();
        QTRY_VERIFY(!search->searching());
        QCOMPARE(search->recentSearches(), QStringList{QStringLiteral("fediverse")});
        // Plain words are not looked up elsewhere unless asked.
        auto searches = server_->requestsTo("GET", QStringLiteral("/api/v2/search"));
        QVERIFY(!searches.isEmpty());
        QVERIFY(!searches.last().url.query().contains(QStringLiteral("resolve=true")));
        search->lookUpElsewhere();
        QTRY_VERIFY(server_->requestsTo("GET", QStringLiteral("/api/v2/search")).last()
                        .url.query().contains(QStringLiteral("resolve=true")));
        search->setScope(QStringLiteral("accounts"));
        QTRY_VERIFY(server_->requestsTo("GET", QStringLiteral("/api/v2/search")).last()
                        .url.query().contains(QStringLiteral("type=accounts")));
        search->clearRecentSearches();
        QVERIFY(search->recentSearches().isEmpty());
    }

    // ---- Batch 9: direct messages ------------------------------------------

    void aConversationOpensAsAChat()
    {
        server_->setDirectMessages(true);
        startSignedIn();
        ChatController* chat = session_->chat();
        chat->openConversation(QStringLiteral("Bob"), QStringLiteral("@bob@other.example"),
                               QStringLiteral("7"));
        QTRY_VERIFY(!chat->loading() && !chat->messages().isEmpty());
        server_->clearLog();
        chat->send(QStringLiteral("See you there"));
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).size(), 1);
        const QJsonObject sent = QJsonDocument::fromJson(
            server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).first().body).object();
        QCOMPARE(sent.value(u"visibility").toString(), QStringLiteral("direct"));
        QVERIFY(sent.value(u"status").toString().startsWith(QStringLiteral("@bob@other.example")));
        QVERIFY(!sent.value(u"in_reply_to_id").toString().isEmpty());
    }

    // ---- Batch 10: quotes ---------------------------------------------------

    void aPostIsQuoted()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(1);
        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        session_->quoteStatus(id);
        QCOMPARE(opened.count(), 1);
        QCOMPARE(composer_->quoting().value(QStringLiteral("statusId")).toString(), id);
        composer_->setQuotePolicy(QStringLiteral("followers"));
        const QJsonObject payload = composer_->buildPayload();
        QCOMPARE(payload.value(u"quoted_status_id").toString(), id);
        QCOMPARE(payload.value(u"quote_approval_policy").toString(), QStringLiteral("followers"));
        // A quote with no words of its own is a post too.
        QVERIFY(composer_->canPost());
        session_->openQuotes(id);
        QTRY_VERIFY(session_->saved()->model()->rowCount() > 0);
    }

    // ---- Batch 10: stories --------------------------------------------------

    void storiesAreGroupedByPersonOwnFirst()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const auto story = [&now](const QString& id, const QString& account, int ageHours, bool seen) {
            return QJsonObject{
                {QStringLiteral("id"), id},
                {QStringLiteral("account"), QJsonObject{{QStringLiteral("id"), account},
                                                        {QStringLiteral("username"), account},
                                                        {QStringLiteral("acct"), account}}},
                {QStringLiteral("url"), QStringLiteral("https://x/%1.jpg").arg(id)},
                {QStringLiteral("type"), QStringLiteral("photo")},
                {QStringLiteral("duration"), 50},
                {QStringLiteral("published_at"), now.addSecs(-3600 * ageHours).toString(Qt::ISODate)},
                {QStringLiteral("expires_at"), now.addSecs(3600 * 30).toString(Qt::ISODate)},
                {QStringLiteral("seen"), seen}};
        };
        const QJsonArray flat{story(QStringLiteral("1"), QStringLiteral("bob"), 1, true),
                              story(QStringLiteral("2"), QStringLiteral("me"), 2, true),
                              story(QStringLiteral("3"), QStringLiteral("bob"), 3, false),
                              story(QStringLiteral("4"), QStringLiteral("old"), 30, false)};
        const QVariantList rail = StoriesController::group(flat, QStringLiteral("me"), now);
        QCOMPARE(rail.size(), 2);   // "old" posted 30 hours ago is gone, whatever it claims
        QCOMPARE(rail.at(0).toMap().value(QStringLiteral("accountId")).toString(), QStringLiteral("me"));
        const QVariantMap bob = rail.at(1).toMap();
        QCOMPARE(bob.value(QStringLiteral("stories")).toList().size(), 2);
        QVERIFY(bob.value(QStringLiteral("unseen")).toBool());
        // Durations are clamped to 3–30 s.
        QCOMPARE(bob.value(QStringLiteral("stories")).toList().at(0).toMap()
                     .value(QStringLiteral("duration")).toDouble(), 30.0);
        // Pixelfed's nodes.
        const QJsonObject nodes{{QStringLiteral("nodes"), QJsonArray{QJsonObject{
            {QStringLiteral("account"), QJsonObject{{QStringLiteral("id"), QStringLiteral("px")}}},
            {QStringLiteral("nodes"), QJsonArray{story(QStringLiteral("9"), QStringLiteral("ignored"), 1, false)}}}}}};
        const QVariantList pixelfed = StoriesController::group(nodes, QStringLiteral("me"), now);
        QCOMPARE(pixelfed.size(), 1);
        QCOMPARE(pixelfed.at(0).toMap().value(QStringLiteral("accountId")).toString(), QStringLiteral("px"));
    }

    // ---- Batch 11: the Nextcloud underneath ---------------------------------

    void nextcloudConnectsWithLoginFlow()
    {
        startSignedIn();
        NextcloudConnection* nc = session_->nextcloud();
        QVERIFY(!nc->connected());
        nc->connectTo(QStringLiteral("https://cloud.example"));
        QTRY_VERIFY(nc->connected());
        QCOMPARE(nc->user(), QStringLiteral("alice"));
        QVERIFY(opened_.contains(QUrl(QStringLiteral("https://cloud.example/login/v2/flow/abc"))));
        // Kept in the keychain for the account, read back on the next start.
        QVERIFY(credentials_->retrieve(QStringLiteral("com.nextcloud.AlohaSocial.nextcloud"),
                                       session_->accountKey()).has_value());
        nc->disconnectFromServer();
        QVERIFY(!nc->connected());
    }

    void assistantTaskTypesAndTonesAreRead()
    {
        // G97 — GET /ocs/v2.php/taskprocessing/tasktypes, ocs.data.
        const QJsonObject data = QJsonDocument::fromJson(R"({"types":{
            "core:text2text:summary":{"name":"Summarize"},
            "core:text2text:changetone":{"name":"Change tone","inputShapeEnumValues":{"tone":[
                {"name":"Friendlier","value":"friendly"},{"name":"More formal","value":"formal"}]}}}})").object();
        QStringList types;
        QVariantList tones;
        NextcloudConnection::parseTaskTypes(data, &types, &tones);
        QCOMPARE(types, (QStringList{QStringLiteral("core:text2text:changetone"),
                                     QStringLiteral("core:text2text:summary")}));
        QCOMPARE(tones.size(), 2);
        QCOMPARE(tones.at(1).toMap().value(QStringLiteral("value")).toString(), QStringLiteral("formal"));
    }

    void davListingsAreParsed()
    {
        const QByteArray xml = R"(<?xml version="1.0"?>
<d:multistatus xmlns:d="DAV:">
 <d:response><d:href>/remote.php/dav/files/alice/Photos/</d:href>
  <d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>
 <d:response><d:href>/remote.php/dav/files/alice/Photos/Beach%20day.jpg</d:href>
  <d:propstat><d:prop><d:resourcetype/><d:getcontentlength>2048</d:getcontentlength>
  <d:getcontenttype>image/jpeg</d:getcontenttype></d:prop></d:propstat></d:response>
 <d:response><d:href>/remote.php/dav/files/alice/Photos/2026/</d:href>
  <d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>
</d:multistatus>)";
        const QVariantList rows = NextcloudConnection::parseListing(
            xml, QStringLiteral("remote.php/dav/files/alice/"), QStringLiteral("Photos"));
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("2026"));
        QVERIFY(rows.at(0).toMap().value(QStringLiteral("folder")).toBool());
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("path")).toString(),
                 QStringLiteral("Photos/Beach day.jpg"));
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("type")).toString(), QStringLiteral("image/jpeg"));
    }
};

QTEST_MAIN(TestSession)
#include "tst_Session.moc"
