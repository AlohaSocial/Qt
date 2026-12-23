// SPDX-License-Identifier: GPL-3.0-or-later
// The pages for Nextcloud Social's own features against a server that answers
// as the real one does: the route, the fields and who may ask. These pages
// once guessed all three and showed nothing, or saved the opposite of what
// was asked.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>
#include <QUrlQuery>

#include "aloha/network/SocialEndpoints.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/ui/EndpointFeed.h"
#include "aloha/ui/ForYou.h"
#include "aloha/ui/ServerPages.h"
#include "aloha/ui/VideoDetails.h"
#include "aloha/ui/AccountMoving.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

struct Answer {
    bool ok = false;
    QVariant data;
    QString error;
    int status = 0;
    bool needsNextcloud = false;
    QString code;
    [[nodiscard]] QVariantMap map() const { return data.toMap(); }
    [[nodiscard]] QVariantList list() const { return data.toList(); }
};

const QByteArray kBearer = "Bearer social-token";
const QByteArray kAppPassword = "Basic " + QByteArray("alice:app-password").toBase64();

}  // namespace

class TestServerPages : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<network::ApiClient> client_;
    std::unique_ptr<ServerPages> pages_;

    static Answer ask(QObject* object)
    {
        auto* call = qobject_cast<ApiCall*>(object);
        Answer a;
        bool done = false;
        connect(call, &ApiCall::finished, call, [&](bool ok, const QVariant& data, const QString& error) {
            a = {ok, data, error, call->status(), call->needsNextcloud(), call->code()};
            done = true;
        });
        [&] { QTRY_VERIFY(done); }();
        return a;
    }

    void connectNextcloud(const QString& password = QStringLiteral("app-password"))
    {
        client_->setNextcloudLogin(QStringLiteral("alice"), password);
    }

    [[nodiscard]] QJsonObject lastBody() const
    {
        return QJsonDocument::fromJson(server_->requests().last().body).object();
    }
    [[nodiscard]] QByteArray lastAuth() const { return server_->requests().last().authorization; }
    [[nodiscard]] QString lastPath() const { return server_->requests().last().url.path(); }

private Q_SLOTS:
    void init()
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        client_ = std::make_unique<network::ApiClient>();
        client_->setNetworkAccessManager(server_.get());
        client_->setApiBase(server_->expectedApiBase());
        client_->setAccessToken(QStringLiteral("social-token"));
        pages_ = std::make_unique<ServerPages>();
        pages_->setAccount(client_.get(), QStringLiteral("1"), QStringLiteral("alice"));
    }
    void cleanup()
    {
        pages_.reset();
        client_.reset();
        server_.reset();
    }

    // -- For you ---------------------------------------------------------------------

    void theSwitchesOfForYouChangeOnlyWhatTheyName()
    {
        QCOMPARE(ask(pages_->interests()).map().value(QStringLiteral("interests")).toList().size(), 4);
        QCOMPARE(lastAuth(), kBearer);
        const Answer paused = ask(pages_->setInterestSettings({{QStringLiteral("paused"), true}}));
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("paused"), true}}));
        const QVariantMap settings = paused.map().value(QStringLiteral("settings")).toMap();
        QVERIFY(settings.value(QStringLiteral("paused")).toBool());
        QVERIFY(settings.value(QStringLiteral("learning")).toBool());
        const Answer reset = ask(pages_->resetInterests());
        QVERIFY(reset.map().value(QStringLiteral("interests")).toList().isEmpty());
        QVERIFY(reset.map().value(QStringLiteral("thin")).toBool());
    }

    void theNoticeIsAnsweredOnce()
    {
        server_->setSocial(QStringLiteral("interests"), QJsonObject{{QStringLiteral("learning"), true}, {QStringLiteral("paused"), false},
                           {QStringLiteral("languages"), QJsonArray{}}, {QStringLiteral("noticeAcknowledged"), false}});
        ForYou* forYou = pages_->forYou();
        forYou->refresh();
        QTRY_VERIFY(forYou->noticeWanted());
        // Before the reader has been told, nothing is collected.
        forYou->opened(QStringLiteral("5"));
        QCOMPARE(forYou->collected(), 0);
        forYou->acknowledge(true);
        QTRY_VERIFY(!forYou->noticeWanted());
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("noticeAcknowledged"), true}}));
        QVERIFY(!forYou->learningOff());
        forYou->acknowledge(false);
        QTRY_VERIFY(forYou->learningOff());
        QCOMPARE(lastBody().value(u"learning"), QJsonValue(false));
    }

    void whatIsReadIsSentInOneGo()
    {
        ForYou* forYou = pages_->forYou();
        QTRY_VERIFY(forYou->settings().value(QStringLiteral("active")).toBool());
        TimelineModel list;
        QList<models::Status> posts;
        for (int n = 1; n <= 6; ++n) {
            models::Status s;
            s.id = QString::number(n);
            posts.append(s);
        }
        list.setStatuses(posts);
        forYou->setModel(&list);
        forYou->onScreen(0, 0, QStringLiteral("home"));   // stood there before the first scroll
        forYou->onScreen(1, 3, QStringLiteral("home"));
        QCOMPARE(forYou->collected(), 0);
        forYou->onScreen(3, 4, QStringLiteral("home"));   // 2 and 3 went by at once
        QCOMPARE(forYou->collected(), 2);
        QTest::qWait(ForYou::kSkipBelowMs + 50);
        forYou->onScreen(5, 5, QStringLiteral("home"));   // the others were looked at
        QCOMPARE(forYou->collected(), 2);
        forYou->opened(QStringLiteral("4"));
        const qsizetype before = server_->requests().size();
        forYou->flush();
        QTRY_COMPARE(server_->requests().size(), before + 1);
        const QJsonArray events = lastBody().value(u"events").toArray();
        QCOMPARE(events.size(), 3);
        QCOMPARE(events.at(2).toObject(), (QJsonObject{{QStringLiteral("status_id"), QStringLiteral("4")},
                 {QStringLiteral("kind"), QStringLiteral("open")}, {QStringLiteral("context"), QStringLiteral("detail")}}));
        QCOMPARE(events.at(0).toObject().value(u"kind").toString(), QStringLiteral("skip"));
        QCOMPARE(events.at(0).toObject().value(u"context").toString(), QStringLiteral("home"));
        forYou->setModel(nullptr);
    }

    void whereLearningIsOffNothingIsCollected()
    {
        server_->setSocial(QStringLiteral("interests"), QJsonObject{{QStringLiteral("learning"), false}, {QStringLiteral("noticeAcknowledged"), true}});
        ForYou* forYou = pages_->forYou();
        forYou->refresh();
        QTRY_VERIFY(forYou->learningOff());
        forYou->opened(QStringLiteral("5"));
        forYou->flush();
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v1/interests/signals")).isEmpty());
    }

    void fewerLikeThisCanBeTakenBack()
    {
        TimelineModel list;
        QList<models::Status> posts;
        for (int n = 1; n <= 3; ++n) {
            models::Status s;
            s.id = QString::number(n);
            posts.append(s);
        }
        list.setStatuses(posts);
        ForYou* forYou = pages_->forYou();
        forYou->setModel(&list);
        forYou->showFewer(QStringLiteral("2"));
        QTRY_VERIFY(forYou->canUndo());
        QCOMPARE(list.rowCount(), 2);
        QCOMPARE(server_->social(QStringLiteral("less")).toArray(), QJsonArray{QStringLiteral("2")});
        forYou->undo();
        QTRY_COMPARE(list.rowCount(), 3);
        QCOMPARE(list.statusIdAt(1), QStringLiteral("2"));
        QVERIFY(server_->social(QStringLiteral("less")).toArray().isEmpty());
        QVERIFY(!forYou->canUndo());
        forYou->setModel(nullptr);
    }

    // -- Discover ----------------------------------------------------------------------

    void aStarterPackIsFollowedWhole()
    {
        QCOMPARE(ask(pages_->starterPacks()).list().size(), 2);
        const QVariantMap pack = ask(pages_->starterPack(QStringLiteral("photographers"))).map();
        QCOMPARE(pack.value(QStringLiteral("accounts")).toList().size(), 2);
        QCOMPARE(pack.value(QStringLiteral("unresolved")).toList().size(), 1);
        QCOMPARE(ask(pages_->followStarterPack(QStringLiteral("photographers"))).list().size(), 2);
        QCOMPARE(ask(pages_->starterPack(QStringLiteral("gone"))).status, 404);
    }

    void popularPhotosGoOnFromWhereTheyStopped()
    {
        QCOMPARE(ask(pages_->popularMedia(QStringLiteral("image"), 0)).list().size(), 4);
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("media")), QStringLiteral("image"));
        QCOMPARE(ask(pages_->popularMedia(QStringLiteral("image"), 4)).list().size(), 2);
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("offset")), QStringLiteral("4"));
    }

    void hashtagsAreFeaturedAndPutBack()
    {
        QCOMPARE(ServerPages::hashtagIn(QStringLiteral(" #Straße_24 ")), QStringLiteral("straße_24"));
        QCOMPARE(ServerPages::hashtagIn(QStringLiteral("写真")), QStringLiteral("写真"));
        QVERIFY(ServerPages::hashtagIn(QStringLiteral("not a tag")).isEmpty());
        QVERIFY(ServerPages::hashtagIn(QStringLiteral("#")).isEmpty());
        QSignalSpy changed(pages_.get(), &ServerPages::ownProfileChanged);
        QCOMPARE(ask(pages_->featuredTagSuggestions()).list().size(), 2);
        const QVariantMap tag = ask(pages_->featureTag(QStringLiteral("cycling"))).map();
        QCOMPARE(tag.value(QStringLiteral("name")).toString(), QStringLiteral("cycling"));
        QCOMPARE(lastBody().value(u"name").toString(), QStringLiteral("cycling"));
        QCOMPARE(ask(pages_->featuredTags()).list().size(), 1);
        QVERIFY(ask(pages_->unfeatureTag(tag.value(QStringLiteral("id")).toString())).ok);
        QCOMPARE(ask(pages_->featuredTags()).list().size(), 0);
        QCOMPARE(changed.count(), 2);

        server_->setFeaturedTags(QStringList(10, QStringLiteral("x")));
        const Answer full = ask(pages_->featureTag(QStringLiteral("eleventh")));
        QVERIFY(!full.ok);
        QCOMPARE(full.error, QStringLiteral("Limit of 10 featured tags reached"));
    }

    void collectionsOfSomebodyElse()
    {
        const QVariantList theirs = ask(pages_->collectionsOf(QStringLiteral("7"))).list();
        QCOMPARE(theirs.size(), 2);
        QSignalSpy feed(pages_.get(), &ServerPages::feedRequested);
        pages_->openCollection(QStringLiteral("31"), QStringLiteral("Harbours"), QStringLiteral("Boats"));
        QCOMPARE(feed.count(), 1);
        const auto items = feed.first().first().value<network::Endpoint>();
        QCOMPARE(items.path, QStringLiteral("api/v1/collections/31/items"));
        QCOMPARE(items.paging, network::Endpoint::Paging::Offset);   // its order is not that of the ids
    }

    void whatAWatchPageSays()
    {
        const QVariantMap said = ask(pages_->videoDetails(QStringLiteral("13"))).map();
        QCOMPARE(said.value(QStringLiteral("title")).toString(), QStringLiteral("Building a boat"));
        QCOMPARE(said.value(QStringLiteral("chapters")).toList().at(1).toMap().value(QStringLiteral("clock")).toString(),
                 QStringLiteral("1:02"));
        QCOMPARE(said.value(QStringLiteral("facts")).toStringList().mid(1),
                 (QStringList{QStringLiteral("How-To"), QStringLiteral("German"), QStringLiteral("Attribution")}));
        QCOMPARE(said.value(QStringLiteral("support")).toString(),
                 QStringLiteral("Buy me a &lt;b&gt;coffee&lt;/b&gt;: <a href=\"https://pay.example/me\">https://pay.example/me</a>."));
        // A post on a server that says none of it.
        QVERIFY(ask(pages_->videoDetails(QStringLiteral("14"))).map().value(QStringLiteral("facts")).toStringList().isEmpty());
    }

    void chaptersWrittenIntoADescription()
    {
        const auto titles = [](const QString& text) {
            QStringList out;
            for (const QVariant& c : video::chaptersIn(text)) {
                out << c.toMap().value(QStringLiteral("clock")).toString() + u' ' + c.toMap().value(QStringLiteral("title")).toString();
            }
            return out;
        };
        QCOMPARE(titles(QStringLiteral("A film\n0:00 Intro\n1:02 - The first\n1:01 stray\n01:02:03: Later")),
                 (QStringList{QStringLiteral("0:00 Intro"), QStringLiteral("1:02 The first"), QStringLiteral("1:02:03 Later")}));
        QVERIFY(titles(QStringLiteral("See 1:02 for that\n2:00 only one")).isEmpty());
        QVERIFY(!video::secondsIn(QStringLiteral("1:75")));
        QVERIFY(!video::secondsIn(QStringLiteral("999999:00")));
        QCOMPARE(video::secondsIn(QStringLiteral("90:05")), 5405.0);
        QCOMPARE(video::clock(-4), QStringLiteral("0:00"));
    }

    // -- Bringing things here ----------------------------------------------------------

    void aListIsSentAsItsFileAndWatched()
    {
        QTemporaryDir dir;
        const auto file = [&](const QString& name, const QByteArray& content) {
            QFile out(dir.filePath(name));
            [&] { QVERIFY(out.open(QIODevice::WriteOnly)); }();
            out.write(content);
            return QUrl::fromLocalFile(out.fileName());
        };
        AccountMoving* moving = pages_->moving();
        // Quotes would end the name early in the request. Windows has no such files.
#ifdef Q_OS_WIN
        const QString name = QStringLiteral("following accounts.csv");
#else
        const QString name = QStringLiteral("following \"accounts\".csv");
#endif
        const QUrl follows = file(name, "Account address\nbob@old.example\n");
        const Answer sent = ask(moving->bring(QStringLiteral("follows"), follows, true));
        QVERIFY2(sent.ok, qPrintable(sent.error));
        QCOMPARE(sent.status, 202);
        QVERIFY(lastPath().endsWith(QLatin1String("/api/v1/migration/follows")));
        QCOMPARE(lastAuth(), kBearer);
        QVERIFY(server_->requests().last().body.contains("bob@old.example\n"));
        QVERIFY(server_->requests().last().body.contains("filename=\"following accounts.csv\""));

        const Answer again = ask(moving->bring(QStringLiteral("follows"), follows, true));
        QCOMPARE(again.status, 409);
        QCOMPARE(again.code, QStringLiteral("import-running"));
        QVERIFY(AccountMoving::reason(again.code, again.error) != again.error);
        QCOMPARE(AccountMoving::reason(QStringLiteral("something-new"), again.error), again.error);

        QVERIFY(ask(moving->imports()).list().first().toMap().value(QStringLiteral("active")).toBool());
        ask(moving->imports());
        const QVariantMap done = ask(moving->imports()).list().first().toMap();
        QVERIFY(!done.value(QStringLiteral("active")).toBool());
        QCOMPARE(done.value(QStringLiteral("title")).toString(), QStringLiteral("People you follow"));
        QCOMPARE(done.value(QStringLiteral("lines")).toStringList(), QStringList{QStringLiteral("gone@old.example: not found")});
        QVERIFY(ask(moving->dismissImport(done.value(QStringLiteral("id")).toString())).list().isEmpty());
    }

    void whatCannotBeSentIsSaidHere()
    {
        const qsizetype before = server_->requests().size();
        const Answer missing = ask(pages_->moving()->bring(QStringLiteral("blocks"), QUrl::fromLocalFile(QStringLiteral("/nowhere/at/all.csv")), true));
        QVERIFY(!missing.ok);
        QTemporaryFile large;
        QVERIFY(large.open());
        QVERIFY(large.resize(11 * 1024 * 1024));
        const Answer tooLarge = ask(pages_->moving()->bring(QStringLiteral("blocks"), QUrl::fromLocalFile(large.fileName()), true));
        QVERIFY(tooLarge.error.contains(QStringLiteral("10 MB")));
        QCOMPARE(server_->requests().size(), before);
        // An archive may be ten times that; this one is no ZIP.
        const Answer archive = ask(pages_->moving()->bring(QStringLiteral("archive"), QUrl::fromLocalFile(large.fileName()), true));
        QCOMPARE(archive.code, QStringLiteral("archive-unreadable"));
        QVERIFY(lastPath().endsWith(QLatin1String("/migration/import")));
        // Pictures of posts are the only ones there is a choice about.
        QVERIFY(ask(pages_->moving()->bring(QStringLiteral("posts"), QUrl::fromLocalFile(large.fileName()), false)).ok);
        QCOMPARE(server_->requests().last().url.query(), QStringLiteral("fetch_media=0"));
    }

    void aVideoIsBroughtByItsAddress()
    {
        const Answer brought = ask(pages_->moving()->bringVideo(QStringLiteral(" https://tube.example/w/1 "), false));
        QCOMPARE(brought.map().value(QStringLiteral("imported")).toInt(), 1);
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("url"), QStringLiteral("https://tube.example/w/1")}, {QStringLiteral("fetch_media"), QStringLiteral("0")}}));
        QCOMPARE(ask(pages_->moving()->bringVideo(QStringLiteral("tube"), true)).code, QStringLiteral("video-address-invalid"));
    }

    // -- Moving ------------------------------------------------------------------------

    void movingHereFromAnOldAccount()
    {
        AccountMoving* moving = pages_->moving();
        QCOMPARE(ask(moving->inspect(QStringLiteral("nobody"))).code, QStringLiteral("account-address-invalid"));
        const QVariantMap old = ask(moving->inspect(QStringLiteral(" alice@old.example "))).map();
        QCOMPARE(lastBody().value(u"handle").toString(), QStringLiteral("alice@old.example"));
        QCOMPARE(old.value(QStringLiteral("acct")).toString(), QStringLiteral("alice@old.example"));
        QCOMPARE(ask(moving->moveHere(QStringLiteral("alice@old.example"), false, true, true)).status, 202);
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("handle"), QStringLiteral("alice@old.example")}, {QStringLiteral("follows"), QStringLiteral("0")},
                                          {QStringLiteral("posts"), QStringLiteral("1")}, {QStringLiteral("fetch_media"), QStringLiteral("1")}}));
        QCOMPARE(lastAuth(), kBearer);
        QCOMPARE(ask(moving->finishStatus()).map().value(QStringLiteral("status")).toString(), QStringLiteral("none"));
        QVERIFY(ask(moving->finishMoveHere(QStringLiteral("alice@old.example"))).data.toString().startsWith(QLatin1String("https://old.example/oauth/")));
        QCOMPARE(ask(moving->finishStatus()).map().value(QStringLiteral("status")).toString(), QStringLiteral("pending"));
    }

    void aliasesTakeTheNextcloudLogin()
    {
        AccountMoving* moving = pages_->moving();
        QVERIFY(ask(moving->aliases()).needsNextcloud);
        connectNextcloud();
        QCOMPARE(ask(moving->addAlias(QStringLiteral("alice@old.example"))).list(), QVariantList{QStringLiteral("https://old.example/@alice")});
        QCOMPARE(lastAuth(), kAppPassword);
        QVERIFY(ask(moving->removeAlias(QStringLiteral("https://old.example/@alice"))).list().isEmpty());
    }

    void movingAwayWantsTheHandleAndThePassword()
    {
        AccountMoving* moving = pages_->moving();
        connectNextcloud();
        QCOMPARE(ask(moving->ownHandle()).data.toString(), QStringLiteral("alice@cloud.example"));
        QVERIFY(AccountMoving::isHandle(QStringLiteral(" @Alice@Cloud.example "), QStringLiteral("alice@cloud.example")));
        QVERIFY(!AccountMoving::isHandle(QStringLiteral("alice"), QStringLiteral("alice@cloud.example")));
        QVERIFY(!AccountMoving::isHandle({}, {}));
        QVERIFY(ask(moving->moveStatus()).map().value(QStringLiteral("mayMove")).toBool());

        const QString target = QStringLiteral("alice@new.example");
        const QString own = QStringLiteral("alice@cloud.example");
        const QString password = QStringLiteral("nextcloud-password");
        QVERIFY(!ask(moving->moveAway(target, own, QStringLiteral("keep"), QStringLiteral("wrong"))).ok);
        QCOMPARE(ask(moving->moveAway(target, QStringLiteral("alice"), QStringLiteral("keep"), password)).code, QStringLiteral("confirm-handle"));
        QCOMPARE(ask(moving->moveAway(QStringLiteral("alice@noalias.example"), own, QStringLiteral("keep"), password)).code, QStringLiteral("alias-missing"));
        QSignalSpy changed(pages_.get(), &ServerPages::ownProfileChanged);
        const Answer moved = ask(moving->moveAway(target, own, QStringLiteral("keep"), password));
        QCOMPARE(moved.map().value(QStringLiteral("movedTo")).toString(), QStringLiteral("https://new.example/@alice"));
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("target"), target}, {QStringLiteral("confirm"), own}, {QStringLiteral("bluesky"), QStringLiteral("keep")}}));
        QCOMPARE(changed.count(), 1);
        QVERIFY(ask(moving->undoMove(password)).map().value(QStringLiteral("movedTo")).toString().isEmpty());
        // Once only: what follows goes out with the app password again.
        ask(moving->moveStatus());
        QCOMPARE(lastAuth(), kAppPassword);
    }

    void peopleOfAnArchiveAreLookedUpAndFollowed()
    {
        QTemporaryFile archive;
        QVERIFY(archive.open());
        archive.write("PK");
        archive.flush();
        AccountMoving* moving = pages_->moving();
        const QUrl file = QUrl::fromLocalFile(archive.fileName());
        QVERIFY(ask(moving->peopleIn(file)).needsNextcloud);
        connectNextcloud();
        const QStringList handles = ask(moving->peopleIn(file)).data.toStringList();
        QCOMPARE(handles.size(), 30);
        QCOMPARE(ask(moving->findPeople(handles)).map().value(QStringLiteral("checked")).toInt(), 25);
        QVERIFY(ask(moving->follow({QStringLiteral("person0@threads.net"), QStringLiteral("a\"b,c")})).ok);
        QVERIFY(server_->requests().last().body.contains("\r\n\r\nAccount address\nperson0@threads.net\n\r\n"));
    }

    void anAccountIsDeletedByItsHandle()
    {
        AccountMoving* moving = pages_->moving();
        QSignalSpy deleted(pages_.get(), &ServerPages::accountDeleted);
        QVERIFY(ask(moving->deleteAccount(QStringLiteral("alice@cloud.example"))).needsNextcloud);
        connectNextcloud();
        const Answer wrong = ask(moving->deleteAccount(QStringLiteral("bob")));
        QCOMPARE(wrong.status, 422);
        QVERIFY(wrong.error.contains(QStringLiteral("alice@cloud.example")));
        QCOMPARE(deleted.count(), 0);
        // Another account is shown before the answer comes: it still counts.
        moving->deleteAccount(QStringLiteral("@alice@cloud.example"));
        pages_->setAccount(client_.get(), QStringLiteral("2"), QStringLiteral("bob"));
        QTRY_COMPARE(deleted.count(), 1);
        QCOMPARE(deleted.first().first().toString(), QStringLiteral("1"));
    }

    // -- About one post ---------------------------------------------------------------

    void whoIsInAPictureIsTheWholeListEachTime()
    {
        QSignalSpy amended(pages_.get(), &ServerPages::postAmended);
        const Answer a = ask(pages_->tagPeople(QStringLiteral("5"), {QStringLiteral("bob@other.example"), QStringLiteral("nobody@x")}));
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("status_id"), QStringLiteral("5")},
                 {QStringLiteral("accounts"), QJsonArray{QStringLiteral("bob@other.example"), QStringLiteral("nobody@x")}}}));
        QCOMPARE(a.list().size(), 1);
        QCOMPARE(amended.count(), 1);
        QCOMPARE(amended.first().at(1).toJsonObject().value(u"tagged_people").toArray().size(), 1);
        QSignalSpy said(pages_.get(), &ServerPages::message);
        pages_->takeMyNameOff(QStringLiteral("5"), {});
        QTRY_COMPARE(said.count(), 1);
        QCOMPARE(amended.count(), 2);
        QCOMPARE(lastPath(), QStringLiteral("/api/v1.1/compose/tag/untagme"));
    }

    void aReplyIsHiddenAtOnceAndComesBackWhenRefused()
    {
        QSignalSpy amended(pages_.get(), &ServerPages::postAmended);
        QSignalSpy said(pages_.get(), &ServerPages::message);
        pages_->setReplyHidden(QStringLiteral("801"), true);
        QCOMPARE(amended.count(), 1);
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses/801/hide_reply")).size(), 1);
        pages_->setReplyHidden(QStringLiteral("9"), true);
        QTRY_COMPARE(said.count(), 1);
        QCOMPARE(amended.count(), 3);
        QVERIFY(amended.last().at(1).toJsonObject().value(u"hidden_by_author").isNull());
    }

    void whoMayReplyAndQuoteChangesOneAtATime()
    {
        QSignalSpy amended(pages_.get(), &ServerPages::postAmended);
        QSignalSpy said(pages_.get(), &ServerPages::message);
        pages_->setInteractionPolicy(QStringLiteral("5"), QStringLiteral("quote_approval_policy"), QStringLiteral("nobody"));
        QTRY_COMPARE(amended.count(), 1);
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("quote_approval_policy"), QStringLiteral("nobody")}}));
        const QJsonObject now = amended.first().at(1).toJsonObject();
        QVERIFY(now.value(u"quote_approval").toObject().value(u"automatic").toArray().isEmpty());
        QCOMPARE(now.value(u"reply_policy").toString(), QStringLiteral("everyone"));
        pages_->setInteractionPolicy(QStringLiteral("9"), QStringLiteral("reply_policy"), QStringLiteral("nobody"));
        QTRY_COMPARE(said.count(), 2);
        QCOMPARE(said.last().first().toString(), QStringLiteral("Record not found"));
        QCOMPARE(amended.count(), 1);
    }

    void aSenderAlwaysLetThroughIsFilteredAgain()
    {
        QCOMPARE(ask(pages_->allowedSenders()).list().size(), 2);
        QVERIFY(ask(pages_->stopAllowing(QStringLiteral("61"))).ok);
        QCOMPARE(server_->requests().last().method, QByteArray("DELETE"));
        const QVariantList left = ask(pages_->allowedSenders()).list();
        QCOMPARE(left.size(), 1);
        QCOMPARE(left.first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("62"));
    }

    void aPlaceIsReadToItsLastPost()
    {
        EndpointFeed feed;
        feed.setClient(client_.get());
        connect(pages_.get(), &ServerPages::feedRequested, &feed,
                [&feed](const network::Endpoint& e, const QString& title, const QString& subtitle) { feed.show(e, title, subtitle); });
        pages_->openPlace({{QStringLiteral("name"), QStringLiteral("Nowhere")}});   // without an id: nothing to open
        QVERIFY(!feed.open());
        pages_->openPlace({{QStringLiteral("id"), QStringLiteral("12")}, {QStringLiteral("name"), QStringLiteral("Lisbon")}});
        QTRY_COMPARE(feed.model()->rowCount(), 2);
        QCOMPARE(feed.title(), QStringLiteral("Lisbon"));
        feed.loadOlder();
        QTRY_COMPARE(feed.model()->rowCount(), 3);
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("max_id")), QStringLiteral("702"));
        QCOMPARE(lastAuth(), kBearer);
    }

    // -- Who is asking ---------------------------------------------------------------

    void withoutTheNextcloudLoginNothingIsSentAndItSaysWhatToDo()
    {
        const Answer answers[] = {ask(pages_->blueskyIdentity()), ask(pages_->heldPosts()),
                                  ask(pages_->revokeApp(QStringLiteral("7")))};
        for (const Answer& a : answers) {
            QVERIFY(!a.ok);
            QVERIFY(a.needsNextcloud);
            QVERIFY(a.error.contains(QStringLiteral("Connect your Nextcloud")));
        }
        for (const auto& r : server_->requests()) {
            QCOMPARE(r.url.path(), QStringLiteral("/api/v1/interests"));   // asked at sign-in
        }
    }

    void theMockRefusesTheTokenWhereTheServerDoes()
    {
        const Answer a = ask(new ApiCall(client_.get(), QStringLiteral("GET"), QStringLiteral("/api/v1/review"),
                                         {}, pages_.get()));
        QVERIFY(!a.ok);
        QCOMPARE(a.status, 401);
        QCOMPARE(a.error, QStringLiteral("Current user is not logged in"));
    }

    void aRefusalIsNotAFeatureThatIsOff()
    {
        connectNextcloud(QStringLiteral("wrong"));
        Answer a = ask(pages_->blueskyIdentity());
        QCOMPARE(a.status, 401);
        QVERIFY(a.error.contains(QStringLiteral("Connect it again")));
        connectNextcloud();
        server_->setSocial(QStringLiteral("bluesky_off"), true);
        a = ask(pages_->blueskyIdentity());
        QCOMPARE(a.status, 404);
        QCOMPARE(a.error, QStringLiteral("Bluesky is not enabled on this server"));
    }

    void anAnswerForTheAccountBeforeIsDropped()
    {
        auto* call = qobject_cast<ApiCall*>(pages_->aiContent());
        int heard = 0;
        connect(call, &ApiCall::finished, this, [&heard] { ++heard; });
        QSignalSpy changed(pages_.get(), &ServerPages::accountChanged);
        pages_->setAccount(client_.get(), QStringLiteral("2"), QStringLiteral("bob"));
        QCOMPARE(changed.count(), 1);
        QVERIFY(ask(pages_->aiContent()).ok);
        QCOMPARE(heard, 0);
        pages_->setAccount(nullptr, {}, {});
        QVERIFY(!pages_->available());
        QVERIFY(!ask(pages_->aiContent()).ok);
    }

    // -- Bluesky ----------------------------------------------------------------------

    void bluesky()
    {
        connectNextcloud();
        QCOMPARE(ask(pages_->blueskyIdentity()).map().value(QStringLiteral("handle")).toString(),
                 QStringLiteral("alice.cloud.example"));
        QCOMPARE(lastAuth(), kAppPassword);
        QCOMPARE(ask(pages_->setBlueskyActive(false)).map().value(QStringLiteral("active")).toBool(), false);
        QCOMPARE(lastBody().value(u"active"), QJsonValue(false));
        QCOMPARE(ask(pages_->setBlueskyPublishBlocks(true)).map().value(QStringLiteral("publish_blocks")).toBool(), true);
        QCOMPARE(ask(pages_->blueskyFeeds()).list().size(), 1);
        QCOMPARE(ask(pages_->blueskySuggestedFeeds()).list().size(), 1);
        QCOMPARE(ask(pages_->blueskyTrends()).list().size(), 1);
        QCOMPARE(ask(pages_->blueskySuggestions()).list().size(), 1);
        QVERIFY(ask(pages_->saveBlueskyFeed(QStringLiteral("at://b/feed/2"))).ok);
        QCOMPARE(lastBody().value(u"feed").toString(), QStringLiteral("at://b/feed/2"));
        QVERIFY(ask(pages_->removeBlueskyFeed(QStringLiteral("at://a/feed/1"))).ok);
        const QVariantList left = ask(pages_->blueskyFeeds()).list();
        QCOMPARE(left.size(), 1);
        QCOMPARE(left.first().toMap().value(QStringLiteral("uri")).toString(), QStringLiteral("at://b/feed/2"));
        const Answer follows = ask(pages_->blueskyFollowFrom(QStringLiteral(" jay.bsky.social ")));
        QCOMPARE(follows.status, 202);
        QCOMPARE(lastBody().value(u"account").toString(), QStringLiteral("jay.bsky.social"));
    }

    void aHandleOfYourOwnTakesYourPasswordAndKeepsNoneOfIt()
    {
        connectNextcloud();
        Answer a = ask(pages_->setBlueskyHandle(QStringLiteral("alice.example"), QString()));
        QCOMPARE(a.status, 403);   // the app password does not confirm
        QCOMPARE(a.error, QStringLiteral("Password confirmation is required"));
        a = ask(pages_->setBlueskyHandle(QStringLiteral("alice.example"), QStringLiteral("wrong")));
        QCOMPARE(a.status, 401);
        QVERIFY(a.error.contains(QStringLiteral("didn't accept the password")));
        a = ask(pages_->setBlueskyHandle(QStringLiteral("alice.example"), QStringLiteral("nextcloud-password")));
        QVERIFY(a.ok);
        QCOMPARE(a.map().value(QStringLiteral("handle")).toString(), QStringLiteral("alice.example"));
        QVERIFY(ask(pages_->removeBlueskyHandle()).ok);
        QCOMPARE(lastAuth(), kAppPassword);
    }

    void aBlueskyFeedPagesByItsLastPost()
    {
        connectNextcloud();
        EndpointFeed feed;
        feed.setClient(client_.get());
        connect(pages_.get(), &ServerPages::feedRequested, &feed,
                [&feed](const network::Endpoint& e, const QString& title) { feed.show(e, title); });
        pages_->openBlueskyFeed(QStringLiteral("at://a/feed/1"), QStringLiteral("Science"));
        QTRY_COMPARE(feed.model()->rowCount(), 2);
        QVERIFY(!feed.exhausted());
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("feed"), QUrl::FullyDecoded),
                 QStringLiteral("at://a/feed/1"));
        feed.loadOlder();
        QTRY_COMPARE(feed.model()->rowCount(), 4);
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("max_id")),
                 QStringLiteral("903"));
        QCOMPARE(lastAuth(), kAppPassword);
        feed.loadOlder();
        QTRY_VERIFY(feed.exhausted());
        QCOMPARE(feed.model()->rowCount(), 4);
    }

    // -- Held posts, calendar --------------------------------------------------------------

    void heldPostsComeWithTheirReasonsAndCanBeTakenBack()
    {
        connectNextcloud();
        const QVariantList held = ask(pages_->heldPosts()).list();
        QCOMPARE(held.size(), 1);
        const QVariantMap first = held.first().toMap();
        QCOMPARE(first.value(QStringLiteral("text")).toString(), QStringLiteral("My first <b>post</b>"));
        QCOMPARE(first.value(QStringLiteral("why")).toString(), QStringLiteral("This is the first post from this account"));
        QVERIFY(ask(pages_->withdrawHeldPost(first.value(QStringLiteral("id")).toString())).ok);
        QCOMPARE(ask(pages_->heldPosts()).list().size(), 0);
        QCOMPARE(ask(pages_->withdrawHeldPost(QStringLiteral("31"))).error, QStringLiteral("no such held post"));
    }

    void anEventGoesIntoTheCalendarAndSaysWhatCameOfIt_data()
    {
        QTest::addColumn<QString>("status");
        QTest::addColumn<bool>("connected");
        QTest::addColumn<QString>("said");
        QTest::newRow("added") << QStringLiteral("1") << true << QStringLiteral("Added to your calendar “Personal”.");
        QTest::newRow("there already") << QStringLiteral("2") << true << QStringLiteral("It is in your calendar already.");
        QTest::newRow("no event") << QStringLiteral("404") << true << QStringLiteral("Event not found");
        QTest::newRow("no calendar") << QStringLiteral("409") << true << QStringLiteral("No writable calendar is available");
        QTest::newRow("not connected") << QStringLiteral("1") << false << QStringLiteral("Connect your Nextcloud in Settings first.");
    }
    void anEventGoesIntoTheCalendarAndSaysWhatCameOfIt()
    {
        QFETCH(QString, status);
        QFETCH(bool, connected);
        QFETCH(QString, said);
        if (connected) {
            connectNextcloud();
        }
        QSignalSpy message(pages_.get(), &ServerPages::message);
        pages_->importEvent(status);
        QTRY_COMPARE(message.count(), 1);
        QCOMPARE(message.first().first().toString(), said);
    }

    // -- Switches ------------------------------------------------------------------------------

    void aSwitchWritesTheFieldTheServerReads()
    {
        QCOMPARE(ask(pages_->aiContent()).map().value(QStringLiteral("hide")).toBool(), false);
        QCOMPARE(lastAuth(), kBearer);
        QVERIFY(ask(pages_->setHideAiContent(true)).ok);
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("hide"), true}}));
        QCOMPARE(ask(pages_->aiContent()).map().value(QStringLiteral("hide")).toBool(), true);
        QVERIFY(ask(pages_->setFilesComments(false)).ok);
        QCOMPARE(lastBody(), (QJsonObject{{QStringLiteral("enabled"), false}}));
        QCOMPARE(ask(pages_->directMessages()).map().value(QStringLiteral("from")).toString(), QStringLiteral("all"));
        QCOMPARE(ask(pages_->setDirectMessages(QStringLiteral("following"))).map().value(QStringLiteral("from")).toString(),
                 QStringLiteral("following"));
        const Answer refused = ask(pages_->setDirectMessages(QStringLiteral("sometimes")));
        QCOMPARE(refused.status, 422);
        QCOMPARE(refused.error, QStringLiteral("from must be all, following or none"));
    }

    void notificationDelivery()
    {
        const QVariantMap now = ask(pages_->notificationDelivery()).map();
        QCOMPARE(now.value(QStringLiteral("mode")).toString(), QStringLiteral("instant"));
        QCOMPARE(now.value(QStringLiteral("times")).toStringList(),
                 (QStringList{QStringLiteral("08:00"), QStringLiteral("18:00")}));
        const Answer digest = ask(pages_->setNotificationDelivery(
            {{QStringLiteral("mode"), QStringLiteral("digest")}, {QStringLiteral("times"), QStringList{QStringLiteral("07:30")}}}));
        QVERIFY(digest.ok);
        QCOMPARE(lastBody().value(u"times").toArray(), QJsonArray{QStringLiteral("07:30")});
        QCOMPARE(digest.map().value(QStringLiteral("mode")).toString(), QStringLiteral("digest"));
        QVERIFY(digest.map().contains(QStringLiteral("quiet")));   // the whole setting comes back
        const Answer refused = ask(pages_->setNotificationDelivery({{QStringLiteral("times"), QStringList{}}}));
        QCOMPARE(refused.error, QStringLiteral("times must name one to four times of day"));
    }

    // -- Apps, channels ----------------------------------------------------------------------------

    void anotherAppIsRevokedWithTheNextcloudLogin()
    {
        QCOMPARE(ask(pages_->authorizedApps()).list().size(), 2);
        QCOMPARE(lastAuth(), kBearer);
        connectNextcloud();
        QVERIFY(ask(pages_->revokeApp(QStringLiteral("7"))).ok);
        QCOMPARE(lastAuth(), kAppPassword);
        QCOMPARE(ask(pages_->authorizedApps()).list().size(), 1);
        QCOMPARE(ask(pages_->revokeApp(QStringLiteral("7"))).error, QStringLiteral("no such authorization"));
    }

    void channels()
    {
        QCOMPARE(ask(pages_->channels()).list().size(), 1);
        QCOMPARE(ask(pages_->createChannel(QString(), QStringLiteral("Trips"), QString())).status, 422);
        QVERIFY(ask(pages_->createChannel(QStringLiteral("trips"), QStringLiteral(" Trips "), QStringLiteral("On the road"))).ok);
        QCOMPARE(lastBody().value(u"name").toString(), QStringLiteral("Trips"));
        QVERIFY(ask(pages_->updateChannel(QStringLiteral("2"), QStringLiteral("Travels"), QString())).ok);
        QCOMPARE(ask(pages_->channels()).list().last().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Travels"));
    }

    // -- Your data out ----------------------------------------------------------------------------------

    void anArchiveArrivesByteForByte()
    {
        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.zip")));
        QCOMPARE(ask(pages_->startExport()).map().value(QStringLiteral("direct")).toBool(), true);
        const Answer a = ask(pages_->exportAccount(file));
        QVERIFY2(a.ok, qPrintable(a.error));
        QFile saved(file.toLocalFile());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), MockServer::archiveBytes());
        QCOMPARE(ApiCall::read(MockServer::archiveBytes()).typeId(), int(QMetaType::QByteArray));
        QCOMPARE(ApiCall::read("a,b\n1,ü\n").toString(), QStringLiteral("a,b\n1,ü\n"));
        // It may take its time.
        QVERIFY(network::social::exportAccount().timeoutMs >= 5 * 60 * 1000);
        QVERIFY(!ask(pages_->exportAccount(QUrl::fromLocalFile(QStringLiteral("/nowhere/at/all.zip")))).ok);
    }

    void aLargeAccountIsWrittenIntoItsFiles()
    {
        server_->setSocial(QStringLiteral("large_account"), true);
        const QVariantMap a = ask(pages_->startExport()).map();
        QCOMPARE(a.value(QStringLiteral("direct")).toBool(), false);
        QCOMPARE(a.value(QStringLiteral("folder")).toString(), QStringLiteral("Aloha Social Backup"));
    }

    void aListIsSavedAsItsTable()
    {
        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("following.csv")));
        QVERIFY(ask(pages_->exportList(QStringLiteral("following"), file)).ok);
        QFile saved(file.toLocalFile());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QVERIFY(saved.readAll().startsWith("Account address\n"));
        const Answer none = ask(pages_->exportList(QStringLiteral("enemies"), file));
        QCOMPARE(none.status, 404);
        QCOMPARE(none.error, QStringLiteral("there is no such list"));
        const QUrl name = pages_->suggestedFile(QStringLiteral("following"), QStringLiteral("csv"));
        QVERIFY(name.fileName().startsWith(QStringLiteral("aloha-social-alice-following-")));
        QVERIFY(name.fileName().endsWith(QStringLiteral(".csv")));
    }

    // -- Looking back ---------------------------------------------------------------------------------------

    void whereItWent()
    {
        const QVariantMap a = ask(pages_->delivery(QStringLiteral("12"))).map();
        const QVariantList servers = a.value(QStringLiteral("instances")).toList();
        QCOMPARE(servers.size(), 2);
        QCOMPARE(servers.first().toMap().value(QStringLiteral("state")).toString(), QStringLiteral("failing"));
    }

    void statistics()
    {
        const QVariantMap s = ask(pages_->statistics(90)).map();
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("days")), QStringLiteral("90"));
        QCOMPARE(s.value(QStringLiteral("posts")).toMap().value(QStringLiteral("total")).toInt(), 42);
        QCOMPARE(s.value(QStringLiteral("by_month")).toMap().size(), 12);
        QTemporaryDir dir;
        const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("s.csv")));
        QVERIFY(ask(pages_->exportStatistics(0, file)).ok);
        QCOMPARE(QUrlQuery(server_->requests().last().url).queryItemValue(QStringLiteral("format")), QStringLiteral("csv"));
    }

    void theYearNamesItsBestPosts()
    {
        const QVariantList reports = ask(pages_->annualReports()).list();
        QCOMPARE(reports.size(), 1);
        const QVariantMap year = reports.first().toMap();
        QCOMPARE(year.value(QStringLiteral("year")).toInt(), 2026);
        QCOMPARE(year.value(QStringLiteral("archetype")).toString(), QStringLiteral("replier"));
        QCOMPARE(year.value(QStringLiteral("posts")).toInt(), 156);
        QCOMPARE(year.value(QStringLiteral("followers")).toInt(), 78);
        const QVariantList best = year.value(QStringLiteral("best")).toList();
        QCOMPARE(best.size(), 1);   // the same post twice is one post
        QCOMPARE(best.first().toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("by_reblogs"));
        QCOMPARE(best.first().toMap().value(QStringLiteral("excerpt")).toString(), QStringLiteral("The best one"));
        pages_->markAnnualReportRead(2026);
        QTRY_VERIFY(!server_->requestsTo("POST", QStringLiteral("/api/v1/annual_reports/2026/read")).isEmpty());
    }

    void theWeekIsTwoNumbers()
    {
        const QVariantMap week = ask(pages_->recap()).map();
        QCOMPARE(week.value(QStringLiteral("this_week")).toInt(), 4);
        QCOMPARE(week.value(QStringLiteral("last_week")).toInt(), 7);
        QCOMPARE(ask(pages_->onThisDay()).list().size(), 2);
        QCOMPARE(ask(pages_->setRecap(true)).map(), (QVariantMap{{QStringLiteral("enabled"), true}}));
        QVERIFY(ask(pages_->recap()).map().value(QStringLiteral("enabled")).toBool());
    }
};

QTEST_MAIN(TestServerPages)
#include "tst_ServerPages.moc"
