// SPDX-License-Identifier: GPL-3.0-or-later
// Batch 3 — feeds that behave like a timeline, against MockServer:
// G12 My Feed / Local / Global, G14 the new-posts pill, gaps and offline,
// G15 read markers, G68 notification paging and mark read, G16 show boosts
// and replies, G17 announcements, G83 the feed chooser, G23 News.
//
// Nothing here touches the person's keychain, settings or cache: the
// credential store is an in-memory one, QSettings writes to a temporary
// directory, and QStandardPaths is in test mode.

#include <QTest>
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
#include "aloha/ui/AnnouncementsModel.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/FeedController.h"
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

QList<int> range(int from, int to)
{
    QList<int> out;
    for (int i = from; i <= to; ++i) {
        out.append(i);
    }
    return out;
}

/// The post ids a model shows, gap rows as "gap".
QStringList shown(const TimelineModel& model)
{
    QStringList out;
    for (const QString& id : model.entryIds()) {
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

}  // namespace

class TestTimeline : public QObject {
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

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const QString& suffix : {QString(), QStringLiteral("-wal"),
                                      QStringLiteral("-shm")}) {
            QFile::remove(path + suffix);
        }
    }

    void seedAccount(const std::function<void(models::ServerCapabilities&)>& caps = {})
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
        a.capabilities.onlyVideoFilter = true;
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
    }

    /// Signed in on a timeline of posts 1…n, the newest 40 loaded.
    void startOnTimeline(int posts)
    {
        server_->setTimeline(range(1, posts));
        seedAccount();
        start();
        QTRY_COMPARE(timeline_->rowCount(), std::min(posts, 40));
        QTRY_VERIFY(!session_->timelineLoading());
    }

    [[nodiscard]] QList<MockServer::LoggedRequest> gets(const QString& suffix) const
    {
        return server_->requestsTo("GET", suffix);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaTimeline"));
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

    // ---- G12: My Feed / Local / Global ----------------------------------

    void localReadsThePublicTimelineWithLocal()
    {
        startOnTimeline(60);
        QCOMPARE(session_->source(), QStringLiteral("home"));
        QCOMPARE(session_->timelineName(), QStringLiteral("My Feed"));
        QVERIFY(!gets(QStringLiteral("/api/v1/timelines/home")).isEmpty());

        server_->clearLog();
        QSignalSpy changed(session_.get(), &SessionController::sourceChanged);
        session_->setSource(QStringLiteral("local"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(session_->timelineName(), QStringLiteral("Local"));
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/timelines/public")).size(), 1);
        const QUrlQuery query(gets(QStringLiteral("/api/v1/timelines/public")).front().url);
        QCOMPARE(query.queryItemValue(QStringLiteral("local")), QStringLiteral("true"));
        QTRY_COMPARE(timeline_->rowCount(), 40);

        server_->clearLog();
        session_->setSource(QStringLiteral("federated"));
        QCOMPARE(session_->timelineName(), QStringLiteral("Global"));
        QTRY_COMPARE(gets(QStringLiteral("/api/v1/timelines/public")).size(), 1);
        QVERIFY(!QUrlQuery(gets(QStringLiteral("/api/v1/timelines/public")).front().url)
                     .hasQueryItem(QStringLiteral("local")));
    }

    void theSourceIsRememberedPerAccount()
    {
        startOnTimeline(10);
        session_->setSource(QStringLiteral("local"));
        QTRY_VERIFY(!session_->timelineLoading());
        session_.reset();

        server_->clearLog();
        start();
        QCOMPARE(session_->source(), QStringLiteral("local"));
        QTRY_VERIFY(!gets(QStringLiteral("/api/v1/timelines/public")).isEmpty());
        QVERIFY(gets(QStringLiteral("/api/v1/timelines/home")).isEmpty());
    }

    void eachSourceKeepsItsOwnCache()
    {
        startOnTimeline(10);
        QTRY_COMPARE(timeline_->rowCount(), 10);
        server_->setOffline(true);
        session_->setSource(QStringLiteral("local"));
        // Nothing cached for Local yet, and no network: an empty list, never
        // My Feed's posts under Local's name.
        QCOMPARE(timeline_->rowCount(), 0);
        session_->setSource(QStringLiteral("home"));
        QCOMPARE(timeline_->rowCount(), 10);
    }

    void aGuestChoosesBetweenLocalAndGlobal()
    {
        models::ServerCapabilities caps;
        const QVariantList guest = FeedController::sourceChoicesFor(caps, false);
        QCOMPARE(guest.size(), 2);
        QCOMPARE(guest.at(0).toMap().value(QStringLiteral("key")).toString(),
                 QStringLiteral("local"));
        QCOMPARE(guest.at(1).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Global"));
        QCOMPARE(FeedController::sourceChoicesFor(caps, true).size(), 3);
        QCOMPARE(FeedController::resolveSource(caps, false, QStringLiteral("home")),
                 QStringLiteral("local"));
    }

    void aFeedTheServerSwitchedOffIsNotOffered()
    {
        models::ServerCapabilities caps;
        caps.localFeedAccess = QStringLiteral("disabled");
        caps.remoteFeedAccess = QStringLiteral("authenticated");
        QVERIFY(!caps.feedSourceAvailable(QStringLiteral("local"), true));
        QVERIFY(caps.feedSourceAvailable(QStringLiteral("federated"), true));
        QVERIFY(!caps.feedSourceAvailable(QStringLiteral("federated"), false));
        QCOMPARE(FeedController::sourceChoicesFor(caps, true).size(), 2);
        // A stored capability survives a restart.
        const auto restored = models::ServerCapabilities::fromJson(caps.toJson());
        QCOMPARE(restored.localFeedAccess, QStringLiteral("disabled"));
    }

    void theInstanceRefreshPicksUpTimelinesAccess()
    {
        server_->setLiveFeedsAccess(QStringLiteral("disabled"), QStringLiteral("public"));
        startOnTimeline(10);
        QTRY_COMPARE(session_->sourceChoices().size(), 2);
        for (const QVariant& c : session_->sourceChoices()) {
            QVERIFY(c.toMap().value(QStringLiteral("key")).toString()
                    != QLatin1String("local"));
        }
    }

    void aModeHasItsOwnSource()
    {
        startOnTimeline(10);
        FeedController* photos = session_->photos();
        photos->refresh();
        QTRY_VERIFY(!photos->loading());
        QCOMPARE(photos->source(), QStringLiteral("home"));

        server_->clearLog();
        photos->setSource(QStringLiteral("local"));
        QTRY_VERIFY(!gets(QStringLiteral("/api/v1/timelines/public")).isEmpty());
        QCOMPARE(QUrlQuery(gets(QStringLiteral("/api/v1/timelines/public")).front().url)
                     .queryItemValue(QStringLiteral("local")),
                 QStringLiteral("true"));
        QCOMPARE(session_->settings()->feedSource(QStringLiteral("photos")),
                 QStringLiteral("local"));
        QCOMPARE(session_->source(), QStringLiteral("home"));   // My Feed's own
    }

    void firstShortsVisitBeforeConfigureIsNotLost()
    {
        server_->setTimeline({1, 2});
        server_->setTimelineKind(1, QStringLiteral("short"));
        server_->setTimelineKind(2, QStringLiteral("video"));
        network::ApiClient client;
        client.setNetworkAccessManager(server_.get());
        client.setApiBase(QUrl(QStringLiteral("https://cloud.example/")));
        FeedController shorts(models::FeedMode::Shorts, &client);
        shorts.refresh();
        QVERIFY(gets(QStringLiteral("/api/v1/timelines/home")).isEmpty());
        models::ServerCapabilities caps;
        caps.onlyShortFilter = true;
        shorts.configure(caps, nullptr, QStringLiteral("fixture-account"), true,
                         QStringLiteral("home"));
        QTRY_COMPARE(shorts.model()->rowCount(), 1);
        QCOMPARE(shorts.model()->statusIdAt(0), QStringLiteral("1"));
    }

    void shortsAreNarrowedByServerBeforePagination()
    {
        // Hundreds of ordinary videos can hide a short beyond the local
        // search budget, but the server returns the short on the first page.
        server_->setTimeline(range(1, 260));
        for (int n = 2; n <= 260; ++n) {
            server_->setTimelineKind(n, QStringLiteral("video"));
        }
        server_->setTimelineKind(1, QStringLiteral("short"));
        seedAccount([](models::ServerCapabilities& caps) { caps.onlyShortFilter = true; });
        start();
        FeedController* shorts = session_->shorts();
        shorts->refresh();
        QTRY_COMPARE(shorts->model()->rowCount(), 1);
        QCOMPARE(shorts->model()->statusIdAt(0), QStringLiteral("1"));
        bool narrowed = false;
        for (const auto& request : gets(QStringLiteral("/api/v1/timelines/home"))) {
            const QUrlQuery query(request.url);
            if (query.hasQueryItem(QStringLiteral("only_short"))) {
                narrowed = true;
                QVERIFY(!query.hasQueryItem(QStringLiteral("only_video")));
                QCOMPARE(query.queryItemValue(QStringLiteral("only_media")), QStringLiteral("true"));
            }
        }
        QVERIFY(narrowed);
    }

    void serverShortsPaginationKeepsItsFilter()
    {
        server_->setTimeline(range(1, 100));
        for (int n = 1; n <= 100; ++n) {
            server_->setTimelineKind(n, n <= 42 ? QStringLiteral("short") : QStringLiteral("video"));
        }
        seedAccount([](models::ServerCapabilities& caps) { caps.onlyShortFilter = true; });
        start();
        FeedController* shorts = session_->shorts();
        shorts->refresh();
        QTRY_COMPARE(shorts->model()->rowCount(), 40);
        QTRY_VERIFY(!shorts->loading());
        shorts->loadOlder();
        QTRY_COMPARE(shorts->model()->rowCount(), 42);
        QCOMPARE(shorts->model()->statusIdAt(41), QStringLiteral("1"));
        bool paginated = false;
        for (const auto& request : gets(QStringLiteral("/api/v1/timelines/home"))) {
            const QUrlQuery query(request.url);
            if (query.hasQueryItem(QStringLiteral("only_short")) &&
                query.hasQueryItem(QStringLiteral("max_id"))) {
                paginated = true;
            }
        }
        QVERIFY(paginated);
    }

    void existingAccountLearnsShortCapabilityAndRefreshesAnOpenMode()
    {
        server_->setTimeline(range(1, 260));
        for (int n = 2; n <= 260; ++n) {
            server_->setTimelineKind(n, QStringLiteral("video"));
        }
        server_->setTimelineKind(1, QStringLiteral("short"));
        seedAccount(); // stored before only_short existed
        start();
        FeedController* shorts = session_->shorts();
        shorts->refresh();
        QTRY_COMPARE(shorts->model()->rowCount(), 1);
        QCOMPARE(shorts->model()->statusIdAt(0), QStringLiteral("1"));
        QVERIFY(shorts->timelineKey().contains(QStringLiteral("server-shorts-v1")));
    }

    // ---- G14: the head, the pill, the gap --------------------------------

    void aRefreshDoesNotResetTheList()
    {
        startOnTimeline(60);
        QSignalSpy resets(timeline_.get(), &QAbstractItemModel::modelReset);
        QSignalSpy inserted(timeline_.get(), &QAbstractItemModel::rowsInserted);
        server_->addToTimeline({61, 62, 63});
        session_->refresh();
        QTRY_COMPARE(timeline_->rowCount(), 43);
        QCOMPARE(resets.count(), 0);
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(inserted.front().at(1).toInt(), 0);
        QCOMPARE(inserted.front().at(2).toInt(), 2);
        QCOMPARE(timeline_->statusIdAt(0), QStringLiteral("63"));
    }

    void newPostsWaitBehindThePillWhileReadingFurtherDown()
    {
        startOnTimeline(60);
        session_->setReadingAtTop(false);
        server_->addToTimeline({61, 62, 63, 64, 65});
        session_->refresh();
        QTRY_COMPARE(session_->newPostsCount(), 5);
        QCOMPARE(timeline_->rowCount(), 40);
        QCOMPARE(timeline_->statusIdAt(0), QStringLiteral("60"));

        QSignalSpy shownSpy(session_.get(), &SessionController::newPostsShown);
        session_->showNewPosts();
        QCOMPARE(shownSpy.count(), 1);
        QCOMPARE(session_->newPostsCount(), 0);
        QCOMPARE(timeline_->rowCount(), 45);
        QCOMPARE(timeline_->statusIdAt(0), QStringLiteral("65"));
    }

    void atTheTopNewPostsJoinAtOnce()
    {
        startOnTimeline(60);
        session_->setReadingAtTop(true);
        server_->addToTimeline({61, 62});
        session_->refresh();
        QTRY_COMPARE(timeline_->rowCount(), 42);
        QCOMPARE(session_->newPostsCount(), 0);
    }

    void withHoldingOffNewPostsJoinAnywhere()
    {
        startOnTimeline(60);
        session_->settings()->setHoldNewPosts(false);
        session_->setReadingAtTop(false);
        server_->addToTimeline({61, 62});
        session_->refresh();
        QTRY_COMPARE(timeline_->rowCount(), 42);
        QCOMPARE(session_->newPostsCount(), 0);
    }

    void thePillCountsOnlyWhatWouldShow()
    {
        startOnTimeline(60);
        session_->settings()->setShowBoosts(false);
        session_->setReadingAtTop(false);
        server_->setTimelineKind(62, QStringLiteral("boost"));
        server_->addToTimeline({61, 62, 63});
        session_->refresh();
        QTRY_COMPARE(session_->newPostsCount(), 2);
    }

    void aFullDisjointHeadLeavesAGapThatLoads()
    {
        startOnTimeline(100);   // 100…61 cached
        server_->addToTimeline(range(101, 160));
        session_->refresh();
        // The head is 160…121; 120…101 are on the server but not here.
        QTRY_COMPARE(timeline_->rowCount(), 81);
        QStringList expected = ids(160, 121);
        expected << QStringLiteral("gap");
        expected << ids(100, 61);
        QCOMPARE(shown(*timeline_), expected);

        server_->clearLog();
        const QString gap = timeline_->gapIdAt(40);
        QVERIFY(!gap.isEmpty());
        session_->loadGap(gap);
        QCOMPARE(session_->fillingGap(), gap);
        QTRY_VERIFY(session_->fillingGap().isEmpty());
        const auto asked = gets(QStringLiteral("/api/v1/timelines/home"));
        QCOMPARE(asked.size(), 1);
        const QUrlQuery query(asked.front().url);
        QCOMPARE(query.queryItemValue(QStringLiteral("max_id")), QStringLiteral("121"));
        QCOMPARE(query.queryItemValue(QStringLiteral("since_id")), QStringLiteral("100"));
        // A short page: the hole is closed.
        QCOMPARE(shown(*timeline_), ids(160, 61));
    }

    void aFullGapPageMovesTheGapDown()
    {
        startOnTimeline(200);   // 200…161
        server_->addToTimeline(range(201, 300));
        session_->refresh();
        QTRY_COMPARE(timeline_->rowCount(), 81);   // 300…261, gap, 200…161

        session_->loadGap(timeline_->gapIdAt(40));
        QTRY_VERIFY(session_->fillingGap().isEmpty());
        // 260…221 filled in; the gap is now under them.
        QStringList expected = ids(300, 221);
        expected << QStringLiteral("gap");
        expected << ids(200, 161);
        QCOMPARE(shown(*timeline_), expected);

        session_->loadGap(timeline_->gapIdAt(80));
        QTRY_VERIFY(session_->fillingGap().isEmpty());
        QCOMPARE(shown(*timeline_), ids(300, 161));
    }

    void olderPagesAreShownBeyondTwoHundred()
    {
        startOnTimeline(400);
        for (int page = 0; page < 6; ++page) {
            const int before = timeline_->rowCount();
            session_->loadOlder();
            QTRY_COMPARE(timeline_->rowCount(), before + 40);
            QTRY_VERIFY(!session_->timelineLoading());
        }
        QCOMPARE(timeline_->rowCount(), 280);
    }

    void olderPostsAlreadyCachedShowWithoutAsking()
    {
        startOnTimeline(400);
        for (int page = 0; page < 6; ++page) {
            const int before = timeline_->rowCount();
            session_->loadOlder();
            QTRY_COMPARE(timeline_->rowCount(), before + 40);
            QTRY_VERIFY(!session_->timelineLoading());
        }
        session_.reset();
        start();   // the next visit shows the first 200 of the 280 cached
        QTRY_VERIFY(timeline_->rowCount() >= 200);
        QTRY_VERIFY(!session_->timelineLoading());
        const int shownNow = timeline_->rowCount();
        server_->clearLog();
        session_->loadOlder();
        QCOMPARE(timeline_->rowCount(), shownNow + 40);
        QVERIFY(gets(QStringLiteral("/api/v1/timelines/home")).isEmpty());
    }

    void noReplyMeansOfflineUntilTheNextRefresh()
    {
        startOnTimeline(10);
        QVERIFY(!session_->offline());
        server_->setOffline(true);
        session_->refresh();
        QTRY_VERIFY(session_->offline());
        QCOMPARE(timeline_->rowCount(), 10);   // the cache stays
        server_->setOffline(false);
        session_->refresh();
        QTRY_VERIFY(!session_->offline());
    }

    void aRefusalIsNotOffline()
    {
        startOnTimeline(10);
        server_->setFailStatusActions(false);
        server_->setRejectTokens(true);
        session_->refresh();
        QTRY_VERIFY(!session_->timelineLoading());
        QVERIFY(!session_->offline());
    }

    // ---- G16: Show boosts / Show replies ---------------------------------

    void showBoostsAndShowRepliesFilterMyFeed()
    {
        server_->setTimelineKind(10, QStringLiteral("boost"));
        server_->setTimelineKind(9, QStringLiteral("reply"));
        server_->setTimelineKind(8, QStringLiteral("selfreply"));
        server_->setTimelineKind(7, QStringLiteral("replytome"));
        startOnTimeline(10);
        QCOMPARE(timeline_->rowCount(), 10);

        session_->settings()->setShowBoosts(false);
        QCOMPARE(timeline_->indexOfStatus(QStringLiteral("10")), -1);
        QCOMPARE(timeline_->rowCount(), 9);

        session_->settings()->setShowReplies(false);
        QCOMPARE(timeline_->indexOfStatus(QStringLiteral("9")), -1);
        // A thread by its author and a reply to the reader stay.
        QVERIFY(timeline_->indexOfStatus(QStringLiteral("8")) >= 0);
        QVERIFY(timeline_->indexOfStatus(QStringLiteral("7")) >= 0);
        QCOMPARE(timeline_->rowCount(), 8);

        session_->settings()->setShowBoosts(true);
        session_->settings()->setShowReplies(true);
        QCOMPARE(timeline_->rowCount(), 10);
    }

    void theFilterRules()
    {
        TimelineModel::FeedFilter filter;
        filter.showReplies = false;
        filter.readerAccountId = QStringLiteral("1");
        models::Status reply;
        reply.id = QStringLiteral("1");
        reply.account.id = QStringLiteral("2");
        reply.inReplyToId = QStringLiteral("0");
        reply.inReplyToAccountId = QStringLiteral("3");
        QVERIFY(!TimelineModel::passes(filter, reply));
        reply.inReplyToAccountId = QStringLiteral("2");
        QVERIFY(TimelineModel::passes(filter, reply));
        reply.inReplyToAccountId = QStringLiteral("1");
        QVERIFY(TimelineModel::passes(filter, reply));
        // A boosted reply was chosen by the booster.
        models::Status boost;
        boost.id = QStringLiteral("5");
        auto inner = reply;
        inner.inReplyToAccountId = QStringLiteral("3");
        boost.reblog = std::make_shared<const models::Status>(inner);
        QVERIFY(TimelineModel::passes(filter, boost));
        filter.showBoosts = false;
        QVERIFY(!TimelineModel::passes(filter, boost));
    }

    void theSettingsArePerAccount()
    {
        SettingsController settings(nullptr);
        settings.setAccountId(QStringLiteral("a"));
        settings.setShowBoosts(false);
        settings.setHoldNewPosts(false);
        settings.setAccountId(QStringLiteral("b"));
        QVERIFY(settings.showBoosts());
        QVERIFY(settings.holdNewPosts());
        settings.setAccountId(QStringLiteral("a"));
        QVERIFY(!settings.showBoosts());
        QVERIFY(!settings.holdNewPosts());
    }

    // ---- G15: markers ----------------------------------------------------

    void theHomeMarkerPlacesTheCaughtUpLine()
    {
        server_->setMarker(QStringLiteral("home"), QStringLiteral("55"));
        startOnTimeline(60);
        QTRY_COMPARE(timeline_->caughtUpId(), QStringLiteral("55"));
        const int row = timeline_->indexOfStatus(QStringLiteral("55"));
        QCOMPARE(row, 5);
        QVERIFY(timeline_->data(timeline_->index(row), TimelineModel::CaughtUpAboveRole)
                    .toBool());
        QVERIFY(!timeline_->data(timeline_->index(4), TimelineModel::CaughtUpAboveRole)
                     .toBool());
    }

    void theCaughtUpLineNeedsSomethingAboveIt()
    {
        server_->setMarker(QStringLiteral("home"), QStringLiteral("60"));
        startOnTimeline(60);
        QTRY_COMPARE(timeline_->caughtUpId(), QStringLiteral("60"));
        QVERIFY(!timeline_->data(timeline_->index(0), TimelineModel::CaughtUpAboveRole)
                     .toBool());
        server_->addToTimeline({61});
        session_->refresh();
        QTRY_COMPARE(timeline_->rowCount(), 41);
        QVERIFY(timeline_->data(timeline_->index(1), TimelineModel::CaughtUpAboveRole)
                    .toBool());
    }

    void theHomeMarkerMovesForwardOnly()
    {
        server_->setMarker(QStringLiteral("home"), QStringLiteral("50"));
        startOnTimeline(60);
        QTRY_COMPARE(timeline_->caughtUpId(), QStringLiteral("50"));
        server_->clearLog();

        session_->markReadUpTo(QStringLiteral("45"));   // behind: ignored
        session_->flushMarkers();
        QCOMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/markers")).size(), 0);

        session_->markReadUpTo(QStringLiteral("58"));
        session_->markReadUpTo(QStringLiteral("60"));
        session_->flushMarkers();
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/markers")).size(), 1);
        const QUrlQuery form(QString::fromUtf8(
            server_->requestsTo("POST", QStringLiteral("/api/v1/markers")).front().body));
        QCOMPARE(form.queryItemValue(QStringLiteral("home[last_read_id]"), QUrl::FullyDecoded),
                 QStringLiteral("60"));
        QCOMPARE(server_->marker(QStringLiteral("home")), QStringLiteral("60"));
        // The line stays where this visit began.
        QCOMPARE(timeline_->caughtUpId(), QStringLiteral("50"));
    }

    void ifTheServerHasNoMarkersTheyStayHere()
    {
        server_->setMarkersMissing(true);
        startOnTimeline(20);
        QTRY_VERIFY(!gets(QStringLiteral("/api/v1/markers")).isEmpty());
        QTRY_VERIFY(!session_->timelineLoading());
        QTest::qWait(20);
        session_->markReadUpTo(QStringLiteral("20"));
        session_->flushMarkers();
        QTest::qWait(20);
        QCOMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/markers")).size(), 0);
        session_.reset();
        // Next visit, the cache's copy places the line.
        server_->addToTimeline({21, 22});
        start();
        QTRY_COMPARE(timeline_->caughtUpId(), QStringLiteral("20"));
    }

    void idsCompareByLengthThenText()
    {
        QVERIFY(models::isNewerId(QStringLiteral("100"), QStringLiteral("99")));
        QVERIFY(!models::isNewerId(QStringLiteral("99"), QStringLiteral("100")));
        QVERIFY(models::isNewerId(QStringLiteral("110"), QStringLiteral("109")));
        QVERIFY(models::isNewerId(QStringLiteral("1"), QString()));
        QVERIFY(!models::isNewerId(QStringLiteral("5"), QStringLiteral("5")));
    }

    // ---- G68: notification paging and mark read --------------------------

    void notificationsPageWithMaxId()
    {
        server_->setNotificationCount(60);
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->rowCount(), 40);
        QVERIFY(!session_->notificationsExhausted());
        server_->clearLog();

        session_->loadOlderNotifications();
        QVERIFY(session_->notificationsLoading());
        QTRY_COMPARE(notifications_->rowCount(), 60);
        QVERIFY(!session_->notificationsLoading());
        QVERIFY(session_->notificationsExhausted());
        const auto asked = gets(QStringLiteral("/api/v1/notifications"));
        QCOMPARE(asked.size(), 1);
        QCOMPARE(QUrlQuery(asked.front().url).queryItemValue(QStringLiteral("max_id")),
                 QStringLiteral("21"));

        session_->loadOlderNotifications();   // nothing more to ask for
        QCOMPARE(gets(QStringLiteral("/api/v1/notifications")).size(), 1);
    }

    void groupedNotificationsPageBelowPageMinId()
    {
        server_->setNotificationCount(50);
        server_->setTimeline(range(1, 5));
        seedAccount([](models::ServerCapabilities& c) { c.groupedNotifications = true; });
        start();
        QTRY_COMPARE(notifications_->rowCount(), 40);
        QCOMPARE(notifications_->newestId(), QStringLiteral("50"));
        server_->clearLog();
        session_->loadOlderNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 50);
        QCOMPARE(QUrlQuery(gets(QStringLiteral("/api/v2/notifications")).front().url)
                     .queryItemValue(QStringLiteral("max_id")),
                 QStringLiteral("11"));
    }

    void aPollKeepsOlderPagesLoaded()
    {
        server_->setNotificationCount(60);
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->rowCount(), 40);
        session_->loadOlderNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 60);
        QSignalSpy resets(notifications_.get(), &QAbstractItemModel::modelReset);
        session_->refreshNotifications();
        QTest::qWait(30);
        QCOMPARE(notifications_->rowCount(), 60);
        QCOMPARE(resets.count(), 0);   // nothing new, nothing moved
    }

    void markAllAsReadSetsTheNotificationsMarker()
    {
        server_->setNotificationCount(30);
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("25"));
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->rowCount(), 30);
        QTRY_COMPARE(notifications_->readMarker(), QStringLiteral("25"));
        QTRY_COMPARE(notifications_->unread(), 5);
        QVERIFY(notifications_->data(notifications_->index(0), NotificationModel::UnreadRole)
                    .toBool());
        QVERIFY(notifications_->data(notifications_->index(5),
                                     NotificationModel::CaughtUpAboveRole).toBool());

        session_->markNotificationsRead();
        QTRY_COMPARE(server_->marker(QStringLiteral("notifications")), QStringLiteral("30"));
        QCOMPARE(notifications_->unread(), 0);
        QVERIFY(!notifications_->data(notifications_->index(0), NotificationModel::UnreadRole)
                     .toBool());
    }

    void openingActivitiesReadsThemButKeepsTheMarks()
    {
        server_->setNotificationCount(30);
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("27"));
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->unread(), 3);
        session_->setNotificationsVisible(true);
        QTRY_COMPARE(server_->marker(QStringLiteral("notifications")), QStringLiteral("30"));
        QTRY_COMPARE(notifications_->unread(), 0);
        // Still drawn as new for this visit.
        QVERIFY(notifications_->data(notifications_->index(2), NotificationModel::UnreadRole)
                    .toBool());
    }

    void withoutUnreadCountTheBadgeCountsAboveTheMarker()
    {
        server_->setNotificationCount(30);
        server_->setUnreadCountMissing(true);
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("26"));
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->unread(), 4);
    }

    void aFilteredListIsNotMarkedRead()
    {
        server_->setNotificationCount(30);
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("20"));
        startOnTimeline(5);
        QTRY_COMPARE(notifications_->rowCount(), 30);
        notifications_->setFilter(QStringLiteral("Mentions"));
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 15);
        session_->setNotificationsVisible(true);
        QTest::qWait(30);
        QCOMPARE(server_->marker(QStringLiteral("notifications")), QStringLiteral("20"));
    }

    // ---- G17: announcements ----------------------------------------------

    void announcementsShowUnreadAndDismiss()
    {
        server_->setServeAnnouncements(true);
        startOnTimeline(5);
        AnnouncementsModel* a = session_->announcements();
        QTRY_COMPARE(a->rowCount(), 1);
        QCOMPARE(a->unreadCount(), 1);
        QVERIFY(a->hasRead());
        a->setShowRead(true);
        QCOMPARE(a->rowCount(), 2);
        a->setShowRead(false);

        a->dismiss(QStringLiteral("1"));
        QCOMPARE(a->rowCount(), 0);
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/announcements/1/dismiss"))
                         .size(),
                     1);
    }

    void announcementReactionsGoBothWays()
    {
        server_->setServeAnnouncements(true);
        startOnTimeline(5);
        AnnouncementsModel* a = session_->announcements();
        QTRY_COMPARE(a->rowCount(), 1);
        a->setShowRead(true);
        const QString thumbs = QStringLiteral("\U0001F44D");
        a->toggleReaction(QStringLiteral("2"), thumbs);
        const auto reactions = [a] {
            return a->data(a->index(1), AnnouncementsModel::ReactionsRole).toList();
        };
        QCOMPARE(reactions().front().toMap().value(QStringLiteral("count")).toInt(), 4);
        QVERIFY(reactions().front().toMap().value(QStringLiteral("me")).toBool());
        QTRY_COMPARE(server_->requestsTo("PUT", QStringLiteral("/reactions/") + thumbs).size(), 1);
        QVERIFY(server_->requestsTo("PUT", QStringLiteral("/reactions/") + thumbs)
                    .front().url.toString(QUrl::FullyEncoded)
                    .endsWith(QLatin1String("/api/v1/announcements/2/reactions/%F0%9F%91%8D")));
        a->toggleReaction(QStringLiteral("2"), thumbs);
        QCOMPARE(reactions().front().toMap().value(QStringLiteral("count")).toInt(), 3);
        QTRY_COMPARE(server_->requestsTo("DELETE", QStringLiteral("/reactions/") + thumbs).size(),
                     1);
    }

    void aServerWithoutAnnouncementsHasNone()
    {
        server_->setAnnouncementsMissing(true);
        startOnTimeline(5);
        QTRY_VERIFY(!gets(QStringLiteral("/api/v1/announcements")).isEmpty());
        QTest::qWait(20);
        QCOMPARE(session_->announcements()->rowCount(), 0);
    }

    // ---- G83 / G23: the feed chooser and News ----------------------------

    void newsIsOfferedOnlyWhereTheServerNarrows()
    {
        SettingsController settings(nullptr);
        settings.setAccountId(QStringLiteral("a"));
        const auto keys = [&settings] {
            QStringList out;
            for (const QVariant& v : settings.feedChoices()) {
                out.append(v.toMap().value(QStringLiteral("key")).toString());
            }
            return out;
        };
        QCOMPARE(keys(), (QStringList{QStringLiteral("home"), QStringLiteral("photos"),
                                      QStringLiteral("video"), QStringLiteral("shorts"),
                                      QStringLiteral("audio")}));
        models::ServerCapabilities caps;
        caps.onlyNewsFilter = true;
        settings.setCapabilities(caps);
        QVERIFY(keys().contains(QStringLiteral("news")));
        QVERIFY(!settings.feedEnabled(QStringLiteral("news")));   // off to begin with
        QVERIFY(settings.setFeedEnabled(QStringLiteral("news"), true));
        QVERIFY(settings.enabledFeeds().contains(QStringLiteral("news")));
        // Without the capability it reads as off, whatever was stored.
        settings.setCapabilities({});
        QVERIFY(!settings.feedEnabled(QStringLiteral("news")));
    }

    void theLastFeedStays()
    {
        SettingsController settings(nullptr);
        settings.setAccountId(QStringLiteral("a"));
        for (const QString& key : {QStringLiteral("home"), QStringLiteral("photos"),
                                   QStringLiteral("video")}) {
            QVERIFY(settings.setFeedEnabled(key, false));
        }
        QCOMPARE(settings.enabledFeeds(), QStringList{QStringLiteral("shorts")});
        QVERIFY(!settings.setFeedEnabled(QStringLiteral("shorts"), false));
        QCOMPARE(settings.enabledFeeds(), QStringList{QStringLiteral("shorts")});
        settings.setAccountId(QStringLiteral("b"));
        QCOMPARE(settings.enabledFeeds().size(), 4);
        settings.setAccountId(QStringLiteral("a"));
        QCOMPARE(settings.enabledFeeds(), QStringList{QStringLiteral("shorts")});
    }

    void theViewMenuFollowsTheFeeds()
    {
        startOnTimeline(5);
        QVERIFY(!session_->actionEnabled(QStringLiteral("view.news")));
        QVERIFY(session_->actionEnabled(QStringLiteral("view.photos")));
        QSignalSpy actions(session_.get(), &SessionController::actionsChanged);
        session_->settings()->setFeedEnabled(QStringLiteral("photos"), false);
        QVERIFY(actions.count() > 0);
        QVERIFY(!session_->actionEnabled(QStringLiteral("view.photos")));
    }

    void newsReadsTheHomeTimelineNarrowed()
    {
        server_->setTimeline(range(1, 5));
        seedAccount([](models::ServerCapabilities& c) { c.onlyNewsFilter = true; });
        start();
        QVERIFY(session_->news()->available());
        server_->clearLog();
        session_->news()->refresh();
        QTRY_VERIFY(!gets(QStringLiteral("/api/v1/timelines/home")).isEmpty());
        QCOMPARE(QUrlQuery(gets(QStringLiteral("/api/v1/timelines/home")).front().url)
                     .queryItemValue(QStringLiteral("only_news")),
                 QStringLiteral("true"));
    }
};

QTEST_MAIN(TestTimeline)
#include "tst_Timeline.moc"
