// SPDX-License-Identifier: GPL-3.0-or-later
// The first steps of a new account: offered once, to somebody who follows
// hardly anybody, with only the pages the server can fill.

#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "aloha/network/testing/MockServer.h"
#include "aloha/ui/GettingStartedController.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {
QJsonObject person(const QString& id, const QString& name)
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("username"), name}, {QStringLiteral("acct"), name},
            {QStringLiteral("display_name"), name}, {QStringLiteral("avatar"), QString()}};
}
}  // namespace

class GettingStartedTest : public QObject {
    Q_OBJECT

    QTemporaryDir settingsDir_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<network::ApiClient> client_;
    std::unique_ptr<GettingStartedController> guide_;

    static models::Account following(int people)
    {
        models::Account me;
        me.id = QStringLiteral("1");
        me.followingCount = people;
        return me;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaGettingStarted"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    }

    void init()
    {
        QSettings().clear();
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        server_->setAnswer("GET", QStringLiteral("/api/v1/trends/tags"),
                           QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("Cats")}},
                                      QJsonObject{{QStringLiteral("name"), QStringLiteral("photography")}}},
                           MockServer::Access::Public);
        server_->setAnswer("GET", QStringLiteral("/api/v1/followed_tags"),
                           QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("cats")},
                                                  {QStringLiteral("following"), true}}});
        server_->setAnswer("GET", QStringLiteral("/api/v2/suggestions"),
                           QJsonArray{QJsonObject{{QStringLiteral("source"), QStringLiteral("staff")},
                                                  {QStringLiteral("account"), person(QStringLiteral("8"), QStringLiteral("carol"))}}});
        // As DiscoveryController answers: nobody resolved in the index.
        server_->setAnswer("GET", QStringLiteral("/api/v1/starter_packs"),
                           QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("nextcloud")},
                                                  {QStringLiteral("name"), QStringLiteral("Nextcloud people")},
                                                  {QStringLiteral("description"), QString()},
                                                  {QStringLiteral("size"), 4},
                                                  {QStringLiteral("accounts"), QJsonArray{}}}},
                           MockServer::Access::Public);
        client_ = std::make_unique<network::ApiClient>();
        client_->setNetworkAccessManager(server_.get());
        client_->setApiBase(QUrl(QStringLiteral("https://cloud.example/")));
        client_->setAccessToken(QStringLiteral("token"));
        guide_ = std::make_unique<GettingStartedController>();
        guide_->setAccount(client_.get(), QStringLiteral("a1"), true);
    }

    void itIsOfferedOnceToAnAccountThatFollowsHardlyAnybody()
    {
        QSignalSpy offered(guide_.get(), &GettingStartedController::offered);
        guide_->consider(following(40));
        QCOMPARE(offered.count(), 0);
        guide_->consider(following(1));
        QCOMPARE(offered.count(), 1);
        guide_->settle(guide_->accountId());
        guide_->consider(following(0));
        QCOMPARE(offered.count(), 1);
        // Another account has its own first time; a guest has none.
        guide_->setAccount(client_.get(), QStringLiteral("a2"), true);
        guide_->consider(following(0));
        QCOMPARE(offered.count(), 2);
        guide_->setAccount(client_.get(), {}, false);
        guide_->consider(following(0));
        QCOMPARE(offered.count(), 2);
    }

    void closingItWhileSwitchingSettlesTheAccountItWasFor()
    {
        guide_->setAccount(client_.get(), QStringLiteral("a2"), true);
        guide_->settle(QStringLiteral("a1"));
        QVERIFY(!guide_->settled());
        guide_->setAccount(client_.get(), QStringLiteral("a1"), true);
        QVERIFY(guide_->settled());
    }

    void onlyThePagesTheServerCanFill()
    {
        guide_->load();
        QVERIFY(guide_->loading());
        QTRY_VERIFY(!guide_->loading());
        QCOMPARE(guide_->steps(), (QStringList{QStringLiteral("interests"), QStringLiteral("people"),
                                               QStringLiteral("bringFollows")}));
        QCOMPARE(guide_->people()->rowCount(), 1);
        QCOMPARE(guide_->packs().size(), 1);

        // A Mastodon with nothing to suggest: no page at all, and no starter
        // packs asked for.
        server_ = std::make_unique<MockServer>(MockServer::Flavour::Mastodon43);
        server_->setAnswer("GET", QStringLiteral("/api/v2/suggestions"), QJsonArray{});
        client_->setNetworkAccessManager(server_.get());
        client_->setApiBase(QUrl(QStringLiteral("https://%1/").arg(server_->host())));
        guide_->setAccount(client_.get(), QStringLiteral("m1"), false);
        guide_->load();
        QTRY_VERIFY(!guide_->loading());
        QCOMPARE(guide_->steps(), QStringList());
        QVERIFY(server_->requestsTo("GET", QStringLiteral("starter_packs")).isEmpty());
    }

    void aHashtagIsFollowedAndPutBackWhenTheServerRefuses()
    {
        guide_->load();
        QTRY_VERIFY(!guide_->loading());
        const auto followed = [this](int i) { return guide_->tags().at(i).toMap().value(QStringLiteral("followed")).toBool(); };
        QVERIFY(followed(0));    // already followed, under another spelling
        QVERIFY(!followed(1));
        guide_->toggleTag(QStringLiteral("photography"));
        QVERIFY(followed(1));
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/tags/photography/follow")).size(), 1);

        QSignalSpy failed(guide_.get(), &GettingStartedController::actionFailed);
        server_->setAnswer("POST", QStringLiteral("/api/v1/tags/photography/unfollow"), QJsonObject{},
                           MockServer::Access::Token, 500);
        guide_->toggleTag(QStringLiteral("photography"));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(followed(1));

        // Something was followed: Home is asked for again on the way out.
        QSignalSpy follows(guide_.get(), &GettingStartedController::followsChanged);
        guide_->settle(guide_->accountId());
        QCOMPARE(follows.count(), 1);
    }

    void aStarterPackIsFollowedAsAWhole()
    {
        guide_->load();
        QTRY_VERIFY(!guide_->loading());
        const auto state = [this] { return guide_->packs().first().toMap().value(QStringLiteral("state")).toString(); };
        server_->setAnswer("POST", QStringLiteral("/api/v1/starter_packs/nextcloud/follow"),
                           QJsonObject{{QStringLiteral("followed"), QJsonArray{QStringLiteral("a@b.example")}}});
        guide_->followPack(QStringLiteral("nextcloud"));
        QCOMPARE(state(), QStringLiteral("busy"));
        QTRY_COMPARE(state(), QStringLiteral("done"));
        QCOMPARE(server_->requests().last().authorization, QByteArray("Bearer token"));

        QSignalSpy failed(guide_.get(), &GettingStartedController::actionFailed);
        server_->setAnswer("POST", QStringLiteral("/api/v1/starter_packs/nextcloud/follow"), QJsonObject{},
                           MockServer::Access::Token, 429);
        guide_->followPack(QStringLiteral("nextcloud"));
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(state(), QString());
    }

    void aLateAnswerIsNotShownToTheNextAccount()
    {
        guide_->load();
        guide_->setAccount(client_.get(), QStringLiteral("a2"), true);
        QTest::qWait(50);
        QVERIFY(guide_->tags().isEmpty());
        QCOMPARE(guide_->people()->rowCount(), 0);
        QVERIFY(!guide_->loading());
    }
};

QTEST_MAIN(GettingStartedTest)
#include "tst_GettingStarted.moc"
