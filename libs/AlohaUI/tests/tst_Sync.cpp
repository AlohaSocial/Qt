// SPDX-License-Identifier: GPL-3.0-or-later
// Keeping up to date: requests that never answer, the stream, waking up,
// paging to the end, the media modes, and answers that come after the
// account they were asked for has gone.
//
// Nothing here touches the person's keychain, settings or cache: the
// credential store is an in-memory one, QSettings writes to a temporary
// directory, and QStandardPaths is in test mode.

#include <QTest>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QWebSocket>
#include <QWebSocketServer>

#include "aloha/network/StreamingClient.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/FeedController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/SyncScheduler.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

const QString kToken = QStringLiteral("mock-access-token");
const QString kHome = QStringLiteral("/api/v1/timelines/home");
const QString kPublic = QStringLiteral("/api/v1/timelines/public");

QList<int> range(int from, int to)
{
    QList<int> out;
    for (int i = from; i <= to; ++i) {
        out.append(i);
    }
    return out;
}

QStringList shown(const TimelineModel* model)
{
    QStringList out;
    for (const QString& id : model->entryIds()) {
        out.append(id.startsWith(QLatin1String("gap:")) ? QStringLiteral("gap") : id);
    }
    return out;
}

QStringList ids(int from, int downTo)
{
    QStringList out;
    for (int i = from; i >= downTo; --i) {
        out.append(QString::number(i));
    }
    return out;
}

QByteArray post(int n, const QString& text = QStringLiteral("Streamed"))
{
    const QJsonObject author{{QStringLiteral("id"), QStringLiteral("2")},
                             {QStringLiteral("username"), QStringLiteral("bob")},
                             {QStringLiteral("acct"), QStringLiteral("bob@other.example")}};
    return QJsonDocument(QJsonObject{
        {QStringLiteral("id"), QString::number(n)},
        {QStringLiteral("created_at"), QStringLiteral("2026-12-01T10:00:00.000Z")},
        {QStringLiteral("content"), QStringLiteral("<p>%1</p>").arg(text)},
        {QStringLiteral("visibility"), QStringLiteral("public")},
        {QStringLiteral("account"), author}}).toJson(QJsonDocument::Compact);
}

}  // namespace

class TestSync : public QObject {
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
    QString accountId_;
    qint64 clock_ = 1000;

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const char* suffix : {"", "-wal", "-shm", ".damaged"}) {
            QFile::remove(path + QLatin1String(suffix));
        }
    }

    void seedAccount(const std::function<void(models::ServerCapabilities&)>& caps = {})
    {
        store::Database db(store::Database::defaultFilePath());
        QVERIFY(db.open());
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = QStringLiteral("alice@cloud.example");
        a.displayName = QStringLiteral("alice");
        a.serverAccountId = QStringLiteral("1");
        a.capabilities.apiBase = a.apiBase;
        a.capabilities.softwareName = QStringLiteral("nextcloud social");
        a.capabilities.onlyVideoFilter = true;
        a.capabilities.onlyMediaFilter = true;
        a.capabilities.emojiReactions = true;
        if (caps) {
            caps(a.capabilities);
        }
        accountId_ = accounts.upsert(a);
        QVERIFY(!accountId_.isEmpty());
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService),
                            accountId_, kToken);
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
        session_->setExternalUrlOpener([](const QUrl&) {});
        session_->scheduler()->setSurroundings({.now = [this] { return clock_; },
                                                .visible = [] { return true; },
                                                .savingPower = [] { return false; }});
    }

    void startOnTimeline(int posts,
                         const std::function<void(models::ServerCapabilities&)>& caps = {})
    {
        server_->setTimeline(range(1, posts));
        seedAccount(caps);
        start();
        QTRY_COMPARE(timeline_->rowCount(), std::min(posts, 40));
        QTRY_VERIFY(!session_->timelineLoading());
    }

    void restart()
    {
        session_.reset();
        start();
    }

    /// The computer slept for ten minutes.
    void wake()
    {
        clock_ += 600;
        session_->scheduler()->look();
    }

    [[nodiscard]] qsizetype asked(const QString& suffix) const
    {
        return server_->requestsTo("GET", suffix).size();
    }

    static QVariant value(const TimelineModel* model, int row, int role)
    {
        return model->data(model->index(row), role);
    }

    /// Photos on a server that picks them out, or not.
    FeedController* photos() { return session_->photos(); }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaSync"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        clock_ = 1000;
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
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

    // ---- When to ask. ---------------------------------------------------

    void theIntervalFollowsTheSurroundings()
    {
        bool visible = true;
        bool saving = false;
        qint64 now = 0;
        SyncScheduler scheduler;
        scheduler.setSurroundings({.now = [&] { return now; },
                                   .visible = [&] { return visible; },
                                   .savingPower = [&] { return saving; }});
        scheduler.setInterval(90);
        QCOMPARE(scheduler.effectiveInterval(), 90);
        visible = false;
        QCOMPARE(scheduler.effectiveInterval(), 180);
        saving = true;
        QCOMPARE(scheduler.effectiveInterval(), 360);
        visible = true;
        saving = false;
        scheduler.setStreaming(true);
        QCOMPARE(scheduler.effectiveInterval(), SyncScheduler::kStreamingInterval);

        scheduler.setStreaming(false);
        scheduler.start();
        QSignalSpy due(&scheduler, &SyncScheduler::due);
        QSignalSpy resumed(&scheduler, &SyncScheduler::resumed);
        for (int i = 0; i < 9; ++i) {
            now += 10;
            scheduler.look();
        }
        QCOMPARE(due.count(), 1);
        QCOMPARE(resumed.count(), 0);
        now += 3600;
        scheduler.look();
        QCOMPARE(due.count(), 1);
        QCOMPARE(resumed.count(), 1);
        now -= 7200;   // the clock was set back
        scheduler.look();
        now += 50;
        scheduler.look();
        QCOMPARE(due.count(), 1);
        now += 40;
        scheduler.look();
        QCOMPARE(due.count(), 2);
    }

    void aRequestThatNeverAnswersIsGivenUpAfterSleep()
    {
        server_->setTimelineKind(61, QStringLiteral("photo"));
        startOnTimeline(60);
        server_->setSilent(QStringLiteral("/timelines/"));
        server_->addToTimeline({61});
        session_->refresh();
        photos()->refresh();
        QVERIFY(session_->timelineLoading());
        QVERIFY(photos()->loading());
        // Those stay unanswered for good.
        server_->forgetSilent();
        session_->refresh();
        QTest::qWait(20);
        QCOMPARE(timeline_->statusIdAt(0), QStringLiteral("60"));

        wake();
        QTRY_COMPARE(timeline_->statusIdAt(0), QStringLiteral("61"));
        QTRY_VERIFY(!session_->timelineLoading());
        QTRY_COMPARE(shown(photos()->model()), ids(61, 61));
        QTRY_VERIFY(!photos()->loading());
    }

    // ---- The stream. ----------------------------------------------------

    void aStreamedPostAfterASilenceShowsAGap()
    {
        startOnTimeline(60);
        auto* stream = session_->streaming();
        // Nothing says what was posted between 60 and 70.
        Q_EMIT stream->statusReceived(QStringLiteral("user"), post(70));
        QCOMPARE(shown(timeline_.get()).mid(0, 3),
                 (QStringList{QStringLiteral("70"), QStringLiteral("gap"),
                              QStringLiteral("60")}));
        // The next one follows on it.
        Q_EMIT stream->statusReceived(QStringLiteral("user"), post(71));
        QCOMPARE(shown(timeline_.get()).mid(0, 3),
                 (QStringList{QStringLiteral("71"), QStringLiteral("70"),
                              QStringLiteral("gap")}));
        // The page from the top fills it, in the order of the ids.
        server_->addToTimeline(range(61, 71));
        session_->refresh();
        QTRY_COMPARE(shown(timeline_.get()).mid(0, 12), ids(71, 60));
    }

    void connectingFetchesWhatWasMissed()
    {
        startOnTimeline(60);
        QWebSocketServer sockets(QStringLiteral("stream"), QWebSocketServer::NonSecureMode);
        QVERIFY(sockets.listen(QHostAddress::LocalHost));
        const QUrl base(QStringLiteral("http://127.0.0.1:%1/").arg(sockets.serverPort()));
        models::ServerCapabilities caps;
        caps.streamingUrl = base;
        server_->addToTimeline({61, 62});
        server_->clearLog();
        session_->streaming()->configure(caps, kToken, base);
        session_->streaming()->start();
        QTRY_VERIFY(session_->streaming()->connected());
        QTRY_COMPARE(shown(timeline_.get()).mid(0, 3), ids(62, 60));
        QCOMPARE(asked(kHome), 1);
        QCOMPARE(session_->scheduler()->effectiveInterval(), SyncScheduler::kStreamingInterval);
        // From here on nothing can be missing.
        Q_EMIT session_->streaming()->statusReceived(QStringLiteral("user"), post(65));
        QCOMPARE(shown(timeline_.get()).mid(0, 2),
                 (QStringList{QStringLiteral("65"), QStringLiteral("62")}));
        session_->streaming()->stop();
        QCOMPARE(session_->scheduler()->effectiveInterval(),
                 session_->settings()->pollIntervalSeconds());
    }

    void editsAndDeletionsReachEveryList()
    {
        server_->setTimelineKind(58, QStringLiteral("photo"));
        startOnTimeline(60);
        photos()->refresh();
        QTRY_COMPARE(shown(photos()->model()), ids(58, 58));
        auto* stream = session_->streaming();
        Q_EMIT stream->statusUpdated(QStringLiteral("user"), post(58, QStringLiteral("Edited")));
        const int row = shown(timeline_.get()).indexOf(QStringLiteral("58"));
        QCOMPARE(value(timeline_.get(), row, TimelineModel::ContentPlainRole).toString(),
                 QStringLiteral("Edited"));
        QCOMPARE(value(photos()->model(), 0, TimelineModel::ContentPlainRole).toString(),
                 QStringLiteral("Edited"));

        Q_EMIT stream->statusDeleted(QStringLiteral("user"), QStringLiteral("58"));
        QVERIFY(!shown(timeline_.get()).contains(QStringLiteral("58")));
        QCOMPARE(photos()->model()->rowCount(), 0);
        server_->setOffline(true);
        restart();
        QVERIFY(timeline_->rowCount() > 0);
        QVERIFY(!shown(timeline_.get()).contains(QStringLiteral("58")));
    }

    void aPostDeletedMeanwhileLeavesWithTheRefresh()
    {
        startOnTimeline(60);
        server_->removeFromTimeline(55);
        session_->refresh();
        QTRY_VERIFY(!shown(timeline_.get()).contains(QStringLiteral("55")));
        QVERIFY(shown(timeline_.get()).contains(QStringLiteral("54")));
    }

    // ---- To the end of My Feed. ------------------------------------------

    void theEndIsTheEnd()
    {
        startOnTimeline(60);
        session_->loadOlder();
        QTRY_COMPARE(shown(timeline_.get()), ids(60, 1));
        QTRY_VERIFY(session_->timelineExhausted());
        server_->clearLog();
        session_->loadOlder();
        session_->loadOlder();
        QTest::qWait(20);
        QCOMPARE(asked(kHome), 0);
    }

    void aFailedOlderPageIsNotAskedForWithEveryPixel()
    {
        startOnTimeline(100);
        server_->setOffline(true);
        session_->loadOlder();
        QTRY_VERIFY(session_->offline());
        server_->clearLog();
        for (int i = 0; i < 5; ++i) {
            session_->loadOlder();
            QTest::qWait(5);
        }
        QCOMPARE(asked(kHome), 0);
        // Back online after a sleep: at once.
        server_->setOffline(false);
        wake();
        QTRY_VERIFY(!session_->offline());
        QTRY_VERIFY(!session_->timelineLoading());
        session_->loadOlder();
        QTRY_COMPARE(timeline_->rowCount(), 80);
    }

    void forYouIsPagedByTheServersCursor()
    {
        startOnTimeline(60);
        session_->setSource(QStringLiteral("interests"));
        QCOMPARE(session_->source(), QStringLiteral("interests"));
        QTRY_COMPARE(timeline_->rowCount(), 40);
        QTRY_VERIFY(!session_->timelineLoading());
        const QStringList first = shown(timeline_.get());
        QVERIFY(first != ids(60, 21));
        session_->loadOlder();
        QTRY_COMPARE(timeline_->rowCount(), 60);
        // Under what was there, in the server's order, each once.
        QCOMPARE(shown(timeline_.get()).mid(0, 40), first);
        const QStringList all = shown(timeline_.get());
        QCOMPARE(QSet<QString>(all.cbegin(), all.cend()).size(), 60);
        QTRY_VERIFY(session_->timelineExhausted());
    }

    // ---- Notifications. --------------------------------------------------

    void manyNewNotificationsLeaveNoHole()
    {
        server_->setNotificationCount(30);
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->rowCount(), 30);
        server_->setNotificationCount(130);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 130);
        QCOMPARE(notifications_->newestId(), QStringLiteral("130"));

        // Too far behind to read all of it: the list starts over.
        server_->setNotificationCount(1000);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->newestId(), QStringLiteral("1000"));
        QCOMPARE(notifications_->rowCount(), 200);
        QVERIFY(!session_->notificationsExhausted());
        session_->loadOlderNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 240);
    }

    void conversationsMoveInsteadOfStartingOver()
    {
        server_->setConversations({1, 2, 3});
        startOnTimeline(5);
        ConversationsModel* list = session_->conversations();
        QTRY_COMPARE(list->rowCount(), 3);
        QTRY_VERIFY(!list->loading());
        QSignalSpy resets(list, &QAbstractItemModel::modelReset);
        QSignalSpy moves(list, &QAbstractItemModel::rowsMoved);
        server_->setConversations({3, 4, 1}, {3, 4});
        list->refresh();
        QTRY_COMPARE(list->unreadCount(), 2);
        QStringList order;
        for (int i = 0; i < list->rowCount(); ++i) {
            order.append(list->data(list->index(i), ConversationsModel::IdRole).toString());
        }
        QCOMPARE(order, (QStringList{QStringLiteral("3"), QStringLiteral("4"),
                                     QStringLiteral("1")}));
        QCOMPARE(resets.count(), 0);
        QCOMPARE(moves.count(), 1);
    }

    // ---- Answers nobody waits for. ---------------------------------------

    void lateAnswersAreNotTheNextAccounts()
    {
        startOnTimeline(5);
        server_->setSilent(QStringLiteral("/api/v1/"));
        session_->refreshFollowedTags();
        session_->refreshNotifications();
        session_->refresh();
        photos()->refresh();
        QSignalSpy leaving(session_.get(), &SessionController::leavingAccount);
        session_->signOut();
        QVERIFY(leaving.count() >= 1);
        server_->setSilent({});
        QTest::qWait(50);
        QVERIFY(session_->followedTags().isEmpty());
        QCOMPARE(timeline_->rowCount(), 0);
        QCOMPARE(photos()->model()->rowCount(), 0);
        QVERIFY(!photos()->loading());
    }

    void aReactionThatFailedIsTakenBack()
    {
        startOnTimeline(5);
        const QString id = timeline_->statusIdAt(0);
        server_->setOffline(true);
        QSignalSpy toast(session_.get(), &SessionController::toast);
        session_->toggleReaction(id, QStringLiteral("🎉"));
        QCOMPARE(value(timeline_.get(), 0, TimelineModel::ReactionsRole).toList().size(), 1);
        QTRY_VERIFY(!toast.isEmpty());
        QCOMPARE(value(timeline_.get(), 0, TimelineModel::ReactionsRole).toList().size(), 0);
    }

    // ---- The cache's health. ---------------------------------------------

    void aNewerDatabaseIsLeftAloneAndSaid()
    {
        {
            store::Database db(store::Database::defaultFilePath());
            QVERIFY(db.open());
            QSqlQuery q(db.connection());
            QVERIFY(q.exec(QStringLiteral("UPDATE schema_meta SET version = 999")));
        }
        start();
        QVERIFY(!session_->storeNotice().isEmpty());
        QSignalSpy changed(session_.get(), &SessionController::storeNoticeChanged);
        session_->dismissStoreNotice();
        QCOMPARE(changed.count(), 1);
        QVERIFY(session_->storeNotice().isEmpty());
    }

    void aVisitedProfileShowsOffline()
    {
        startOnTimeline(5);
        ProfileController* profile = session_->profile();
        session_->openProfile(QStringLiteral("1"));
        QTRY_VERIFY(profile->timeline()->rowCount() > 0);
        QTRY_VERIFY(!profile->loading());
        const int posts = profile->timeline()->rowCount();
        server_->setOffline(true);
        restart();
        session_->openProfile(QStringLiteral("1"));
        profile = session_->profile();
        QTRY_VERIFY(!profile->error().isEmpty());
        QCOMPARE(profile->displayName(), QStringLiteral("alice"));
        QVERIFY(profile->timeline()->rowCount() > 0);
        QVERIFY(profile->timeline()->rowCount() <= posts);
        // Somebody never visited is not made up.
        session_->openProfile(QStringLiteral("44"));
        QTRY_VERIFY(!profile->loading());
        QCOMPARE(profile->timeline()->rowCount(), 0);
        QVERIFY(profile->displayName().isEmpty());
    }

    // ---- The media modes. ------------------------------------------------

    void aModeShowsItsCacheOffline()
    {
        for (int n : range(1, 60)) {
            server_->setTimelineKind(n, QStringLiteral("photo"));
        }
        startOnTimeline(60);
        photos()->refresh();
        QTRY_COMPARE(photos()->model()->rowCount(), 40);
        server_->setOffline(true);
        restart();
        photos()->refresh();
        QCOMPARE(photos()->model()->rowCount(), 40);   // at once
        QTRY_VERIFY(photos()->offline());
        QVERIFY(!photos()->loading());
        QCOMPARE(photos()->model()->rowCount(), 40);
        QVERIFY(photos()->errorText().isEmpty());
        server_->setOffline(false);
        photos()->refresh();
        QTRY_VERIFY(!photos()->offline());
    }

    void aModeCatchesUpAfterALongAbsence()
    {
        for (int n : range(1, 400)) {
            server_->setTimelineKind(n, QStringLiteral("photo"));
        }
        startOnTimeline(40);
        photos()->refresh();
        QTRY_COMPARE(shown(photos()->model()), ids(40, 1));
        server_->addToTimeline(range(41, 200));
        photos()->refresh();
        // The newest, not what came right after the newest known, and
        // nothing below them that would look like the next one.
        QTRY_COMPARE(shown(photos()->model()), ids(200, 161));
        // Reading on fills the hole and goes on below it.
        for (int until : {121, 81, 41, 1}) {
            QTRY_VERIFY(!photos()->loading());
            photos()->loadOlder();
            QTRY_COMPARE(shown(photos()->model()), ids(200, until));
        }
    }

    void aModeIsReadToItsEnd()
    {
        for (int n : range(1, 300)) {
            server_->setTimelineKind(n, QStringLiteral("photo"));
        }
        startOnTimeline(300);
        photos()->refresh();
        QTRY_COMPARE(photos()->model()->rowCount(), 40);
        for (int rows = 80; rows <= 300; rows += 40) {
            QTRY_VERIFY(!photos()->loading());
            photos()->loadOlder();
            QTRY_COMPARE(photos()->model()->rowCount(), rows);
        }
        QTRY_VERIFY(!photos()->loading());
        photos()->loadOlder();
        QTRY_COMPARE(photos()->model()->rowCount(), 300);   // more than 200
        QTRY_VERIFY(photos()->exhausted());
        server_->clearLog();
        photos()->loadOlder();
        QVERIFY(!photos()->loading());
        QCOMPARE(asked(kHome), 0);
    }

    void aModePickedOutHereLooksOnlySoFarAtOnce()
    {
        const auto plain = [](models::ServerCapabilities& caps) {
            caps.onlyMediaFilter = false;
        };
        server_->setTimelineKind(500, QStringLiteral("photo"));
        server_->setTimelineKind(100, QStringLiteral("photo"));
        startOnTimeline(500, plain);
        server_->clearLog();
        photos()->refresh();
        QTRY_COMPARE(shown(photos()->model()), ids(500, 500));
        QTRY_VERIFY(!photos()->loading());
        QCOMPARE(asked(kHome), 5);
        QVERIFY(!photos()->exhausted());

        // 300…101: nothing, and it says so.
        server_->clearLog();
        photos()->loadOlder();
        QTRY_VERIFY(photos()->canLookFurther());
        QCOMPARE(asked(kHome), 5);
        QCOMPARE(photos()->model()->rowCount(), 1);

        // It goes on from there, not from the start again.
        server_->clearLog();
        photos()->loadOlder();
        QTRY_COMPARE(shown(photos()->model()),
                     (QStringList{QStringLiteral("500"), QStringLiteral("100")}));
        QTRY_VERIFY(photos()->exhausted());
        QCOMPARE(asked(kHome), 3);
        QVERIFY(!photos()->canLookFurther());
    }

    void newPostsThatAreNotForTheModeDoNotStopIt()
    {
        const auto plain = [](models::ServerCapabilities& caps) {
            caps.onlyMediaFilter = false;
        };
        for (int n : {10, 20, 90}) {
            server_->setTimelineKind(n, QStringLiteral("photo"));
        }
        startOnTimeline(30, plain);
        photos()->refresh();
        QTRY_COMPARE(photos()->model()->rowCount(), 2);
        // Sixty posts of text first: the old anchor gave the same answer
        // for ever.
        server_->addToTimeline(range(31, 160));
        photos()->refresh();
        QTRY_COMPARE(shown(photos()->model()),
                     (QStringList{QStringLiteral("90"), QStringLiteral("20"),
                                  QStringLiteral("10")}));
    }

    void forYouCanBeChosenInAMode()
    {
        for (int n : range(1, 60)) {
            server_->setTimelineKind(n, QStringLiteral("photo"));
        }
        startOnTimeline(60);
        photos()->setSource(QStringLiteral("interests"));
        QCOMPARE(photos()->source(), QStringLiteral("interests"));
        QTRY_COMPARE(photos()->model()->rowCount(), 40);
        QTRY_VERIFY(!photos()->loading());
        photos()->loadOlder();
        QTRY_COMPARE(photos()->model()->rowCount(), 60);
        QTRY_VERIFY(photos()->exhausted());
    }

    void aServerThatRefusesIsQuoted()
    {
        startOnTimeline(5, [](models::ServerCapabilities& caps) {
            caps.onlyNewsFilter = true;
        });
        server_->setRejectTokens(true);
        photos()->refresh();
        QTRY_VERIFY(!photos()->errorText().isEmpty());
        QVERIFY(!photos()->offline());
        QVERIFY(!photos()->loading());
    }
};

QTEST_MAIN(TestSync)
#include "tst_Sync.moc"
