// SPDX-License-Identifier: GPL-3.0-or-later
// Signing in the way a person does: an address typed, the browser opened,
// its answer sent to the local port, the code exchanged. The other suites
// hand finish() a token, which is how a sign-in that never completed stayed
// unnoticed. Also what a sign-in must never do: show one server's token to
// another, use a Nextcloud's cookies, or lose an account to a locked keyring.

#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

#include "aloha/network/NetworkManager.h"
#include "aloha/network/OAuthFlow.h"
#include "aloha/network/StreamingClient.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/NextcloudConnection.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/ServerFinder.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SignInController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

const QString kHost = QStringLiteral("cloud.example");

/// A keyring that is there but does not open.
class LockedStore final : public platform::MemoryCredentialStore {
public:
    bool locked = false;
    std::optional<QString> retrieve(const QString& service, const QString& key) override
    {
        return locked ? std::nullopt : MemoryCredentialStore::retrieve(service, key);
    }
    [[nodiscard]] bool lastReadFailed() const override { return locked; }
};

/// A Nextcloud on 127.0.0.1 that answers every request with a session
/// cookie and keeps what it was sent.
class CookieServer : public QTcpServer {
public:
    QList<QByteArray> seen;
    QByteArray answer = "{}";
    CookieServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                seen.append(s->readAll());
                s->write("HTTP/1.1 200 OK\r\nSet-Cookie: nc_session=first; path=/\r\n"
                         "Content-Type: application/json\r\nContent-Length: "
                         + QByteArray::number(answer.size()) + "\r\nConnection: close\r\n\r\n" + answer);
                s->disconnectFromHost();
            });
        });
        listen(QHostAddress::LocalHost);
    }
    [[nodiscard]] QUrl url(const QString& path = QStringLiteral("/")) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path));
    }
};

}  // namespace

class TestSignIn : public QObject {
    Q_OBJECT

private:
    QTemporaryDir settingsDir_;
    std::unique_ptr<LockedStore> credentials_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<TimelineModel> timeline_;
    std::unique_ptr<ThreadModel> thread_;
    std::unique_ptr<ComposerController> composer_;
    std::unique_ptr<NotificationModel> notifications_;
    std::unique_ptr<SessionController> session_;
    QList<QUrl> browser_;

    static void removeCache()
    {
        for (const char* suffix : {"", "-wal", "-shm"}) {
            QFile::remove(store::Database::defaultFilePath() + QLatin1String(suffix));
        }
    }

    void cacheRegistration()
    {
        network::ClientRegistration r;
        r.clientId = QStringLiteral("mock-client-id");
        r.clientSecret = QStringLiteral("mock-client-secret");
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kClientService), kHost,
                            QString::fromUtf8(QJsonDocument(r.toJson()).toJson()));
    }

    /// The browser, after the person has said yes.
    int answerFromBrowser(const QByteArray& extraPath = {})
    {
        const QUrlQuery asked(browser_.last());
        QUrl url(asked.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded));
        if (!extraPath.isEmpty()) {
            url.setPath(QString::fromUtf8(extraPath));
        } else {
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("code"), QStringLiteral("abc"));
            q.addQueryItem(QStringLiteral("state"), asked.queryItemValue(QStringLiteral("state")));
            url.setQuery(q);
        }
        QNetworkAccessManager nam;
        QNetworkReply* reply = nam.get(QNetworkRequest(url));
        QSignalSpy done(reply, &QNetworkReply::finished);
        if (!done.wait(5000)) {
            return 0;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        return status;
    }

    void startSession(QNetworkAccessManager* network)
    {
        timeline_ = std::make_unique<TimelineModel>();
        thread_ = std::make_unique<ThreadModel>();
        composer_ = std::make_unique<ComposerController>();
        notifications_ = std::make_unique<NotificationModel>();
        session_ = std::make_unique<SessionController>(timeline_.get(), thread_.get(), composer_.get(),
                                                       notifications_.get(), nullptr, network);
        session_->setExternalUrlOpener([this](const QUrl& url) { browser_.append(url); });
    }

public Q_SLOTS:
    void openInBrowser(const QUrl& url) { browser_.append(url); }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaSignIn"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
        // Never the person's own browser.
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "openInBrowser");
        QDesktopServices::setUrlHandler(QStringLiteral("http"), this, "openInBrowser");
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        credentials_ = std::make_unique<LockedStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        browser_.clear();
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

    void aTypedAddressSignsIn_data()
    {
        QTest::addColumn<int>("flavour");
        QTest::addColumn<bool>("cached");
        QTest::addColumn<QString>("tokenPath");
        const QString nc = QStringLiteral("/index.php/apps/social/oauth/token");
        const QString root = QStringLiteral("/oauth/token");
        QTest::newRow("first time") << int(MockServer::Flavour::NextcloudRewritten) << false << root;
        QTest::newRow("known server") << int(MockServer::Flavour::NextcloudRewritten) << true << root;
        QTest::newRow("no rewrite rules") << int(MockServer::Flavour::NextcloudNoRewrite) << false << nc;
        QTest::newRow("Mastodon") << int(MockServer::Flavour::Mastodon43) << false << root;
    }

    void aTypedAddressSignsIn()
    {
        QFETCH(int, flavour);
        QFETCH(bool, cached);
        QFETCH(QString, tokenPath);
        server_ = std::make_unique<MockServer>(MockServer::Flavour(flavour));
        if (cached) {
            cacheRegistration();
        }
        SignInController flow(server_.get());
        QSignalSpy succeeded(&flow, &SignInController::succeeded);
        flow.probe(server_->host());
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Found);
        flow.authorise();
        QTRY_COMPARE(browser_.size(), 1);
        QCOMPARE(browser_.last().host(), server_->host());
        // A favicon or a port scan is not the answer, and does not end it.
        QCOMPARE(answerFromBrowser("/favicon.ico"), 404);
        QCOMPARE(answerFromBrowser(), 200);
        QTRY_COMPARE(succeeded.count(), 1);
        const auto exchanges = server_->requestsTo("POST", QStringLiteral("/oauth/token"));
        QVERIFY(!exchanges.isEmpty());
        QCOMPARE(exchanges.last().url.path(), tokenPath);
    }

    void oneContinueGoesFromTheAddressToTheAccount()
    {
        SignInController flow(server_.get());
        QSignalSpy succeeded(&flow, &SignInController::succeeded);
        QVERIFY(!flow.working());
        flow.connectTo(QStringLiteral("@alice@") + kHost);
        QVERIFY(flow.working());
        flow.connectTo(kHost);   // pressed twice: once is enough
        QTRY_COMPARE(browser_.size(), 1);
        QCOMPARE(flow.phase(), SignInController::Phase::Authorising);
        // The page for when no browser came up, or the wrong one did.
        QCOMPARE(flow.approvalUrl(), browser_.last().toString(QUrl::FullyEncoded));
        QVERIFY(!flow.browserDidNotOpen());
        flow.copyApprovalLink();
        QCOMPARE(QGuiApplication::clipboard()->text(), flow.approvalUrl());
        QCOMPARE(answerFromBrowser(), 200);
        QTRY_COMPARE(succeeded.count(), 1);
        QVERIFY(!flow.working());
        QVERIFY(flow.approvalUrl().isEmpty());
    }

    /// The server takes new people on `page`.
    void openSignUp(const QString& page)
    {
        server_->setAnswer("GET", QStringLiteral("/api/v2/instance"),
                           QJsonObject{{QStringLiteral("domain"), kHost},
                                       {QStringLiteral("title"), QStringLiteral("Example")},
                                       {QStringLiteral("registrations"),
                                        QJsonObject{{QStringLiteral("enabled"), !page.isEmpty()},
                                                    {QStringLiteral("url"), page}}},
                                       {QStringLiteral("rules"),
                                        QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("1")},
                                                               {QStringLiteral("text"), QStringLiteral("Be nice.")}}}},
                                       {QStringLiteral("contact"),
                                        QJsonObject{{QStringLiteral("email"), QStringLiteral("hello@cloud.example")}}}},
                           MockServer::Access::Public);
    }

    void aNewAccountComesBackSignedIn()
    {
        openSignUp(QStringLiteral("https://cloud.example/index.php/apps/social/signup"));
        SignInController flow(server_.get());
        QSignalSpy succeeded(&flow, &SignInController::succeeded);
        flow.createAccountAt(kHost);
        QTRY_COMPARE(browser_.size(), 1);
        QVERIFY(flow.creatingAccount());
        // The sign-up page, taking the whole authorisation request along.
        const QUrl opened = browser_.last();
        QCOMPARE(opened.path(), QStringLiteral("/index.php/apps/social/signup"));
        const QUrl back(QUrlQuery(opened).queryItemValue(QStringLiteral("return"), QUrl::FullyDecoded));
        QCOMPARE(back.path(), QStringLiteral("/oauth/authorize"));
        QVERIFY(!QUrlQuery(back).queryItemValue(QStringLiteral("client_id")).isEmpty());
        browser_.append(back);
        QCOMPARE(answerFromBrowser(), 200);
        QTRY_COMPARE(succeeded.count(), 1);
        QVERIFY(!flow.creatingAccount());
    }

    void aSignUpPageElsewhereOrNoneIsNotOpened()
    {
        for (const char* page : {"https://evil.example/signup", "http://cloud.example/signup", ""}) {
            openSignUp(QString::fromLatin1(page));
            SignInController flow(server_.get());
            flow.createAccountAt(kHost);
            QTRY_COMPARE(flow.phase(), SignInController::Phase::Failed);
            QVERIFY(flow.errorMessage().contains(QStringLiteral("not taking new people")));
        }
        QCOMPARE(browser_.size(), 0);
    }

    void aServerFromTheDirectoryIsShownInFull()
    {
        QFile file(QFINDTESTDATA("../../AlohaNetwork/tests/data/directory-vectors.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject vectors = QJsonDocument::fromJson(file.readAll()).object();
        const auto vector = [&vectors](const char* name) {
            return vectors.value(QLatin1String(name)).toString();
        };
        for (const char* name : {"keys", "servers"}) {
            server_->setAnswer("GET", QStringLiteral("/lists/%1.json").arg(QLatin1String(name)),
                               QJsonDocument::fromJson(vector(name).toUtf8()).object(),
                               MockServer::Access::Public);
        }
        ServerFinder finder(server_.get(), {});
        finder.directory()->setSource(
            QUrl(QStringLiteral("https://cloud.example/lists/")),
            {{QStringLiteral("root"),
              QByteArray::fromBase64(vector("root").toLatin1(), QByteArray::Base64UrlEncoding)}});
        finder.directory()->setClock([] {
            return QDateTime::fromString(QStringLiteral("2026-12-20T00:00:00Z"), Qt::ISODate);
        });
        finder.load();
        QVERIFY(finder.loading());
        QTRY_VERIFY(!finder.loading());
        QVERIFY(!finder.failed());
        QCOMPARE(finder.servers().size(), 2);

        const auto value = [&finder](const QString& label) {
            for (const QVariant& row : finder.current().value(QStringLiteral("rows")).toList()) {
                if (row.toMap().value(QStringLiteral("label")) == label) {
                    return row.toMap().value(QStringLiteral("value")).toString();
                }
            }
            return QString();
        };
        openSignUp(QStringLiteral("https://cloud.example/signup"));
        finder.show(kHost);
        QCOMPARE(value(QStringLiteral("Country")), QStringLiteral("Germany"));
        QCOMPARE(value(QStringLiteral("Run by")), QStringLiteral("Example e.V. (Netherlands)"));
        QCOMPARE(value(QStringLiteral("Minimum age")), QStringLiteral("16"));
        // Its entry says nothing about Bluesky.
        QCOMPARE(value(QStringLiteral("Bluesky")), QStringLiteral("No Bluesky"));
        QTRY_COMPARE(value(QStringLiteral("Contact")), QStringLiteral("hello@cloud.example"));
        // The rules of today are the server's own.
        QCOMPARE(finder.current().value(QStringLiteral("rules")).toStringList(),
                 QStringList{QStringLiteral("Be nice.")});
        QVERIFY(!finder.current().value(QStringLiteral("closed")).toBool());

        openSignUp({});
        finder.show(kHost);
        QTRY_VERIFY(finder.current().value(QStringLiteral("closed")).toBool());
        finder.showList();
        QVERIFY(finder.current().isEmpty());
    }

    void aFailureKeepsTheScreenAndContinueWorksAgain()
    {
        SignInController flow(server_.get());
        flow.connectTo(QStringLiteral("nobody.example"));
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Failed);
        QVERIFY(!flow.errorMessage().isEmpty());
        QVERIFY(!flow.working());
        flow.connectTo(kHost);
        QVERIFY(flow.errorMessage().isEmpty());
        QTRY_COMPARE(browser_.size(), 1);
    }

    void sayingNoInTheBrowserIsNotAnError()
    {
        SignInController flow(server_.get());
        flow.connectTo(kHost);
        QTRY_COMPARE(browser_.size(), 1);
        const QUrlQuery asked(browser_.last());
        QUrl url(asked.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("error"), QStringLiteral("access_denied"));
        q.addQueryItem(QStringLiteral("state"), asked.queryItemValue(QStringLiteral("state")));
        url.setQuery(q);
        QNetworkAccessManager nam;
        std::unique_ptr<QNetworkReply> reply(nam.get(QNetworkRequest(url)));
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Idle);
        QVERIFY(flow.errorMessage().isEmpty());
        flow.connectTo(kHost);
        QTRY_COMPARE(browser_.size(), 2);
    }

    void readingWithoutSigningInFindsTheServerAndOpensNoBrowser()
    {
        startSession(server_.get());
        session_->signInFlow()->lookAt(kHost);
        QTRY_VERIFY(session_->connected());
        QVERIFY(!session_->signedIn());
        QTRY_VERIFY(timeline_->rowCount() > 0);
        QCOMPARE(browser_.size(), 0);
    }

    void aSecondSignInWorksAndNeverSeesTheFirstToken()
    {
        SignInController flow(server_.get());
        QSignalSpy succeeded(&flow, &SignInController::succeeded);
        for (int round = 1; round <= 2; ++round) {
            server_->clearLog();
            flow.begin(round == 1 ? QStringLiteral("first") : QStringLiteral("add"));
            flow.probe(kHost);
            QTRY_COMPARE(flow.phase(), SignInController::Phase::Found);
            flow.authorise();
            QTRY_COMPARE(browser_.size(), round);
            for (const auto& r : server_->requests()) {
                QVERIFY2(r.authorization.isEmpty(), qPrintable(r.url.toString()));
            }
            QCOMPARE(answerFromBrowser(), 200);
            QTRY_COMPARE(succeeded.count(), round);
        }
    }

    void aCancelledSignInCanBeTriedAgain()
    {
        SignInController flow(server_.get());
        QSignalSpy succeeded(&flow, &SignInController::succeeded);
        flow.probe(kHost);
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Found);
        flow.authorise();
        QTRY_COMPARE(browser_.size(), 1);
        flow.cancel();
        flow.probe(kHost);
        QTRY_COMPARE(flow.phase(), SignInController::Phase::Found);
        flow.authorise();
        QTRY_COMPARE(browser_.size(), 2);
        QCOMPARE(answerFromBrowser(), 200);
        QTRY_COMPARE(succeeded.count(), 1);
    }

    void metadataCannotPointTheCodeElsewhere()
    {
        const QUrl base(QStringLiteral("https://cloud.example/index.php/apps/social/"));
        const auto s = network::AuthorisationServer::fromMetadata(
            QJsonObject{{QStringLiteral("authorization_endpoint"), QStringLiteral("file:///etc/passwd")},
                        {QStringLiteral("token_endpoint"), QStringLiteral("https://evil.example/token")},
                        {QStringLiteral("revocation_endpoint"), QStringLiteral("https://cloud.example/r")}},
            base);
        QCOMPARE(s.authorizationEndpoint, base.resolved(QUrl(QStringLiteral("oauth/authorize"))));
        QCOMPARE(s.tokenEndpoint, base.resolved(QUrl(QStringLiteral("oauth/token"))));
        QCOMPARE(s.revocationEndpoint, QUrl(QStringLiteral("https://cloud.example/r")));
    }

    void theStreamingAddressHasToBelongToTheServer()
    {
        using network::StreamingClient;
        const QUrl api(QStringLiteral("https://example.social/"));
        QVERIFY(StreamingClient::mayStreamFrom(QUrl(QStringLiteral("wss://example.social")), api));
        QVERIFY(StreamingClient::mayStreamFrom(QUrl(QStringLiteral("wss://streaming.example.social")), api));
        QVERIFY(StreamingClient::mayStreamFrom(QUrl(QStringLiteral("wss://streaming.x.org")),
                                               QUrl(QStringLiteral("https://social.x.org/"))));
        QVERIFY(!StreamingClient::mayStreamFrom(QUrl(QStringLiteral("ws://example.social")), api));
        QVERIFY(!StreamingClient::mayStreamFrom(QUrl(QStringLiteral("wss://evil.social")), api));
        QVERIFY(!StreamingClient::mayStreamFrom(QUrl(QStringLiteral("wss://social")), api));
        QVERIFY(!StreamingClient::mayStreamFrom(QUrl(), api));
    }

    void credentialsStayOnTheAccountsServer()
    {
        network::ApiClient client;
        client.setNetworkAccessManager(server_.get());
        client.setApiBase(QUrl(QStringLiteral("https://cloud.example/")));
        client.setAccessToken(QStringLiteral("secret"));
        for (const char* url : {"https://other.example/api/v1/x", "https://cloud.example:8443/api/v1/x",
                                "http://cloud.example/api/v1/timelines/home?max_id=3"}) {
            const auto done = client.get(QUrl(QLatin1String(url)));
            QTRY_VERIFY(done.isFinished());
        }
        const auto sent = server_->requests();
        QCOMPARE(sent.size(), 3);
        QVERIFY(sent.at(0).authorization.isEmpty());
        QVERIFY(sent.at(1).authorization.isEmpty());
        // Its own server, written without the s: asked securely.
        QCOMPARE(sent.at(2).url.scheme(), QStringLiteral("https"));
        QCOMPARE(sent.at(2).authorization, QByteArray("Bearer secret"));
    }

    void noCookieIsEverKeptOrSent()
    {
        CookieServer nextcloud;
        network::ApiClient client;
        client.setApiBase(nextcloud.url());
        for (int i = 0; i < 2; ++i) {
            const auto done = client.get(nextcloud.url(QStringLiteral("/api/v1/x")));
            QTRY_VERIFY(done.isFinished());
        }
        QCOMPARE(nextcloud.seen.size(), 2);
        QVERIFY(!nextcloud.seen.last().toLower().contains("cookie:"));
    }

    void aServerThatNeverAnswersIsATransportError()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        network::ApiClient client;
        client.setApiBase(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(silent.serverPort())));
        network::Endpoint e;
        e.path = QStringLiteral("api/v1/x");
        e.timeoutMs = 300;
        const auto done = client.send(e);
        QTRY_VERIFY_WITH_TIMEOUT(done.isFinished(), 5000);
        QVERIFY(!done.result());
        QCOMPARE(done.result().error().kind, network::ApiError::Kind::Transport);
    }

    void aNextcloudOnlyRouteAsksForTheConnection()
    {
        network::ApiClient client;
        client.setNetworkAccessManager(server_.get());
        client.setApiBase(QUrl(QStringLiteral("https://cloud.example/")));
        client.setAccessToken(QStringLiteral("social-token"));
        network::Endpoint e;
        e.path = QStringLiteral("api/v1/social/bluesky/identity");
        e.auth = network::Endpoint::Auth::NextcloudLogin;
        auto done = client.send(e);
        QTRY_VERIFY(done.isFinished());
        QCOMPARE(done.result().error().kind, network::ApiError::Kind::NeedsNextcloud);
        QCOMPARE(server_->requests().size(), 0);
        client.setNextcloudLogin(QStringLiteral("alice"), QStringLiteral("app-pw"));
        done = client.send(e);
        QTRY_VERIFY(done.isFinished());
        QCOMPARE(server_->requests().last().authorization,
                 "Basic " + QByteArray("alice:app-pw").toBase64());
    }

    void connectingANextcloudWorksOnAFreshStart()
    {
        CookieServer nextcloud;
        nextcloud.answer = "{\"poll\":{\"token\":\"t\",\"endpoint\":\""
                         + nextcloud.url(QStringLiteral("/nc/login/v2/poll")).toEncoded() + "\"},\"login\":\""
                         + nextcloud.url(QStringLiteral("/nc/login/v2/flow/x")).toEncoded() + "\"}";
        startSession(nullptr);   // as main.cpp starts it: no manager given
        QVERIFY(session_->networkAccessManager() != nullptr);
        // In a folder, which the address must keep.
        session_->nextcloud()->connectTo(nextcloud.url(QStringLiteral("/nc")).toString());
        QTRY_COMPARE(browser_.size(), 1);
        QVERIFY(nextcloud.seen.first().startsWith("POST /nc/index.php/login/v2 "));
        session_->nextcloud()->cancel();
    }

    void aNextcloudAddressIsHttpsAndItsAnswersItsOwn()
    {
        startSession(nullptr);
        auto* nc = session_->nextcloud();
        nc->connectTo(QStringLiteral("http://cloud.example.com"));
        QVERIFY(nc->error().contains(QLatin1String("https://")));
        CookieServer nextcloud;
        nextcloud.answer = "{\"poll\":{\"token\":\"t\",\"endpoint\":\"https://evil.example/poll\"},"
                           "\"login\":\"file:///Applications\"}";
        nc->connectTo(nextcloud.url().toString());
        QTRY_VERIFY(nc->error().contains(QLatin1String("another server")));
        QCOMPARE(browser_.size(), 0);
    }

    void aLockedKeyringDoesNotEndTheSignIn()
    {
        QString id;
        {
            store::Database db(store::Database::defaultFilePath());
            QVERIFY(db.open());
            store::AccountRepository accounts(db);
            store::StoredAccount a;
            a.instanceHost = kHost;
            a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
            a.handle = QStringLiteral("alice@cloud.example");
            a.serverAccountId = QStringLiteral("1");
            id = accounts.upsert(a);
        }
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService), id,
                            QStringLiteral("mock-access-token"));
        credentials_->locked = true;
        startSession(server_.get());
        QVERIFY(!session_->signedIn());
        // Opened meanwhile: "Sign in" finds the sign-in it already has.
        credentials_->locked = false;
        session_->signInAgain(id);
        QVERIFY(session_->signedIn());
        QCOMPARE(browser_.size(), 0);
        // And the next start simply starts.
        session_.reset();
        startSession(server_.get());
        QVERIFY(session_->signedIn());
    }
};

QTEST_MAIN(TestSignIn)
#include "tst_SignIn.moc"
