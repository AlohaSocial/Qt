// SPDX-License-Identifier: GPL-3.0-or-later
// Batch 4 — desktop notifications and presence, against MockServer and fake
// platform services: G65 which notifications are raised and where a click
// goes, G66 the tray menu and close to tray, G114 the badge, G116 the login
// entry (as files and settings in a temporary directory), G67 the richer
// Activities rows, G64 follow requests.
//
// Nothing here reaches the person's system: no notification is posted, no
// tray icon appears, no login item is registered, and settings, cache and
// credentials are temporary.

#include <QTest>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QWindow>

#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/ActionTable.h"
#include "aloha/platform/AutostartService.h"
#include "aloha/platform/GlobalShortcut.h"
#include "aloha/platform/BadgeService.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/platform/TrayService.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/DraftRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/DesktopController.h"
#include "aloha/ui/DesktopNotifier.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/NotificationResponder.h"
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

class FakeNotifications : public platform::NotificationService {
public:
    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] QString unavailableReason() const override { return {}; }
    void post(const platform::DesktopNotification& n) override { posted.append(n); }
    void withdraw(const QString& key) override { withdrawn.append(key); }
    void click(const QString& target) { Q_EMIT activated(target); }
    void press(const platform::DesktopNotification& n, const char* action,
               const QString& text = {})
    {
        Q_EMIT actionTriggered(QString::fromLatin1(action), n.payload, text);
    }
    void prepare(const QList<QList<platform::NotificationAction>>& sets) override
    {
        prepared = sets;
    }

    QList<platform::DesktopNotification> posted;
    QStringList withdrawn;
    QList<QList<platform::NotificationAction>> prepared;
};

/// The Linux kind: asked at once, answered later.
class FakeShortcut : public platform::GlobalShortcut {
public:
    bool setEnabled(bool on) override { enabled = on; return true; }
    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] QString keyText() const override { return key; }
    void answer(bool granted) { Q_EMIT resolved(granted); }

    bool enabled = false;
    QString key = QStringLiteral("Ctrl+Alt+N");
};

class FakeTray : public platform::TrayService {
public:
    [[nodiscard]] bool available() const override { return true; }
    void setVisible(bool v) override { visible = v; }
    [[nodiscard]] bool isVisible() const override { return visible; }
    void setUnread(int n) override { unread = n; }
    void setToolTip(const QString& t) override { toolTip = t; }
    void setMenu(const QList<MenuItem>& items) override { menu = items; }
    [[nodiscard]] QRect geometry() const override { return iconAt; }
    bool showMessage(const QString& title, const QString&) override
    {
        messages.append(title);
        return true;
    }
    [[nodiscard]] QStringList menuIds() const
    {
        QStringList out;
        for (const MenuItem& i : menu) {
            out.append(i.id);
        }
        return out;
    }
    void choose(const QString& id) { Q_EMIT menuTriggered(id); }

    bool visible = false;
    int unread = 0;
    QString toolTip;
    QList<MenuItem> menu;
    QRect iconAt;
    QStringList messages;
};

models::Account person(const QString& id, const QString& name)
{
    models::Account a;
    a.id = id;
    a.username = name;
    a.acct = name + QStringLiteral("@other.example");
    a.displayName = name;
    return a;
}

/// One notification, n minutes old, newest id = id.
models::Notification note(const QString& id, models::NotificationKind kind,
                          int minutesAgo = 1, bool withStatus = true)
{
    models::Notification n;
    n.id = id;
    n.newestId = id;
    n.oldestId = id;
    n.kind = kind;
    n.kindRaw = models::notificationKindToString(kind);
    n.createdAt = QDateTime::currentDateTimeUtc().addSecs(-60 * minutesAgo);
    n.sampleAccounts = {person(QStringLiteral("2"), QStringLiteral("bob"))};
    if (withStatus) {
        models::Status s;
        s.id = QStringLiteral("s") + id;
        s.content = QStringLiteral("<p>Hello from post %1</p>").arg(id);
        s.account = person(QStringLiteral("1"), QStringLiteral("alice"));
        n.status = s;
    }
    return n;
}

NotifierInput baseInput(QList<models::Notification> page)
{
    NotifierInput in;
    in.page = std::move(page);
    in.markerKnown = true;
    in.readMarker = QStringLiteral("10");
    in.now = QDateTime::currentDateTimeUtc();
    in.accountAddedAt = in.now.addDays(-30);
    in.kinds = SettingsController::notificationKindKeys();
    return in;
}

QStringList keys(const QList<platform::DesktopNotification>& list)
{
    QStringList out;
    for (const auto& n : list) {
        out.append(n.key);
    }
    return out;
}

QStringList ids(const QList<models::Notification>& list)
{
    QStringList out;
    for (const auto& n : list) {
        out.append(n.id);
    }
    return out;
}

}  // namespace

class TestDesktop : public QObject {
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
    std::unique_ptr<FakeNotifications> system_;
    std::unique_ptr<FakeTray> tray_;
    std::unique_ptr<platform::NullBadgeService> badge_;
    std::unique_ptr<DesktopController> desktop_;
    QString accountId_;
    bool appActive_ = false;

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const QString& suffix : {QString(), QStringLiteral("-wal"),
                                      QStringLiteral("-shm")}) {
            QFile::remove(path + suffix);
        }
    }

    /// Signed in an hour ago, unless told otherwise.
    void seedAccount(qint64 signedInSecondsAgo = 3600,
                     const std::function<void(models::ServerCapabilities&)>& caps = {})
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
        if (caps) {
            caps(a.capabilities);
        }
        accountId_ = accounts.upsert(a);
        QVERIFY(!accountId_.isEmpty());
        QSqlQuery q(db.connection());
        q.prepare(QStringLiteral("UPDATE account SET added_at = ? WHERE id = ?"));
        q.addBindValue(QDateTime::currentSecsSinceEpoch() - signedInSecondsAgo);
        q.addBindValue(accountId_);
        QVERIFY(q.exec());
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
        system_ = std::make_unique<FakeNotifications>();
        tray_ = std::make_unique<FakeTray>();
        badge_ = std::make_unique<platform::NullBadgeService>();
        session_ = std::make_unique<SessionController>(
            timeline_.get(), thread_.get(), composer_.get(), notifications_.get(),
            nullptr, server_.get());
        session_->setExternalUrlOpener([](const QUrl&) {});
        DesktopController::Services services;
        services.notifications = system_.get();
        services.tray = tray_.get();
        services.badge = badge_.get();
        desktop_ = std::make_unique<DesktopController>(session_.get(), notifications_.get(),
                                                       services);
        desktop_->setAppActiveProvider([this] { return appActive_; });
    }

    void stop()
    {
        desktop_.reset();
        session_.reset();
        composer_.reset();
        thread_.reset();
        notifications_.reset();
        timeline_.reset();
        system_.reset();
        tray_.reset();
        badge_.reset();
    }

    void startSignedIn(int notes)
    {
        server_->setNotificationCount(notes);
        server_->setTimeline({1, 2, 3});
        seedAccount();
        start();
        QTRY_COMPARE(notifications_->rowCount(), std::min(notes, 40));
        QTRY_VERIFY(session_->notificationsMarkerKnown());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaDesktop"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        appActive_ = false;
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
    }

    void cleanup()
    {
        stop();
        server_.reset();
        platform::CredentialStore::setOverride(nullptr);
        credentials_.reset();
        removeCache();
    }

    // ---- G65: the rules, one by one -------------------------------------

    void nothingIsDecidedBeforeTheMarkerIsKnown()
    {
        NotifierInput in = baseInput({note(QStringLiteral("12"), models::NotificationKind::Mention)});
        in.markerKnown = false;
        const NotifierDecision d = DesktopNotifier::decide(in);
        QVERIFY(d.post.isEmpty());
        QVERIFY(d.settled.isEmpty());
    }

    void whatWasReadIsNotRaised()
    {
        const NotifierDecision d = DesktopNotifier::decide(baseInput(
            {note(QStringLiteral("12"), models::NotificationKind::Mention),
             note(QStringLiteral("10"), models::NotificationKind::Mention),
             note(QStringLiteral("9"), models::NotificationKind::Favourite)}));
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("12")});
        QCOMPARE(ids(d.settled), QStringList{QStringLiteral("12")});
    }

    void raisedOnceAndAGrownGroupAgain()
    {
        NotifierInput in = baseInput({note(QStringLiteral("12"), models::NotificationKind::Favourite)});
        in.raised.insert(QStringLiteral("12"), 1);
        QVERIFY(DesktopNotifier::decide(in).post.isEmpty());

        // The same group, now of three: raised again under the same key.
        in.page.front().groupCount = 3;
        in.page.front().isGroup = true;
        const NotifierDecision d = DesktopNotifier::decide(in);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("12")});
        QVERIFY(d.post.front().title.contains(QStringLiteral("others")));
    }

    void theBacklogAndStaleOnesAreSettledSilently()
    {
        NotifierInput in = baseInput(
            {note(QStringLiteral("13"), models::NotificationKind::Mention, 2),
             note(QStringLiteral("12"), models::NotificationKind::Mention, 13 * 60),
             note(QStringLiteral("11"), models::NotificationKind::Mention, 5)});
        in.accountAddedAt = in.now.addSecs(-4 * 60);   // signed in 4 minutes ago
        const NotifierDecision d = DesktopNotifier::decide(in);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("13")});
        // The stale one and the one from before sign-in never come back.
        QCOMPARE(ids(d.settled), (QStringList{QStringLiteral("12"), QStringLiteral("11"),
                                              QStringLiteral("13")}));
    }

    void switchedOffAndOnScreenAreSettledSilently()
    {
        const QList<models::Notification> page{
            note(QStringLiteral("13"), models::NotificationKind::Mention),
            note(QStringLiteral("12"), models::NotificationKind::Favourite)};
        NotifierInput off = baseInput(page);
        off.enabled = false;
        NotifierDecision d = DesktopNotifier::decide(off);
        QVERIFY(d.post.isEmpty());
        QCOMPARE(d.settled.size(), 2);

        NotifierInput likesOff = baseInput(page);
        likesOff.kinds.removeAll(QStringLiteral("likes"));
        d = DesktopNotifier::decide(likesOff);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("13")});
        QCOMPARE(d.settled.size(), 2);

        NotifierInput activities = baseInput(page);
        activities.activitiesOnScreen = true;
        d = DesktopNotifier::decide(activities);
        QVERIFY(d.post.isEmpty());
        QCOMPARE(d.settled.size(), 2);

        NotifierInput thread = baseInput(page);
        thread.threadOnScreen = QStringLiteral("s13");
        d = DesktopNotifier::decide(thread);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("12")});
    }

    void quietHoursAndAPauseHoldWithoutSettling()
    {
        NotifierInput in = baseInput({note(QStringLiteral("13"), models::NotificationKind::Mention)});
        in.quiet = true;
        NotifierDecision d = DesktopNotifier::decide(in);
        QVERIFY(d.post.isEmpty());
        QVERIFY(d.settled.isEmpty());
        QCOMPARE(d.held, 1);
        in.quiet = false;
        in.paused = true;
        d = DesktopNotifier::decide(in);
        QVERIFY(d.post.isEmpty() && d.settled.isEmpty());
        in.paused = false;
        QCOMPARE(DesktopNotifier::decide(in).post.size(), 1);
    }

    void quietHoursWrapMidnight()
    {
        QVERIFY(DesktopNotifier::inQuietHours(22, 7, QTime(23, 30)));
        QVERIFY(DesktopNotifier::inQuietHours(22, 7, QTime(3, 0)));
        QVERIFY(!DesktopNotifier::inQuietHours(22, 7, QTime(7, 0)));
        QVERIFY(!DesktopNotifier::inQuietHours(22, 7, QTime(12, 0)));
        QVERIFY(DesktopNotifier::inQuietHours(13, 15, QTime(14, 59)));
        QVERIFY(!DesktopNotifier::inQuietHours(8, 8, QTime(8, 0)));
    }

    void manyAtOnceBecomeOneSummary()
    {
        QList<models::Notification> page;
        for (int i = 20; i > 14; --i) {
            page.append(note(QString::number(i), models::NotificationKind::Favourite));
        }
        const NotifierDecision d = DesktopNotifier::decide(baseInput(page));
        QCOMPARE(d.post.size(), 1);
        QCOMPARE(d.post.front().key, QStringLiteral("activities-summary"));
        QCOMPARE(d.post.front().target, QStringLiteral("activities"));
        QCOMPARE(d.post.front().title, QStringLiteral("6 new activities"));
        QCOMPARE(d.settled.size(), 6);
    }

    void aFewArePostedOldestFirst()
    {
        const NotifierDecision d = DesktopNotifier::decide(baseInput(
            {note(QStringLiteral("13"), models::NotificationKind::Mention),
             note(QStringLiteral("12"), models::NotificationKind::Mention)}));
        QCOMPARE(keys(d.post), (QStringList{QStringLiteral("12"), QStringLiteral("13")}));
    }

    void whatANotificationSaysAndWhereItGoes()
    {
        models::Notification mention = note(QStringLiteral("13"), models::NotificationKind::Mention);
        platform::DesktopNotification p = DesktopNotifier::present(mention, {});
        QCOMPARE(p.title, QStringLiteral("bob mentioned you"));
        QCOMPARE(p.body, QStringLiteral("Hello from post 13"));
        QCOMPARE(p.target, QStringLiteral("status:s13"));
        QCOMPARE(p.threadId, QStringLiteral("s13"));
        QVERIFY(p.urgent);

        models::Notification direct = mention;
        direct.status->visibility = models::Visibility::Direct;
        QCOMPARE(DesktopNotifier::present(direct, {}).title,
                 QStringLiteral("bob sent you a private message"));

        // A content warning stands in for what it covers.
        mention.status->spoilerText = QStringLiteral("Spoilers");
        QCOMPARE(DesktopNotifier::present(mention, {}).body, QStringLiteral("Spoilers"));

        models::Notification like = note(QStringLiteral("12"), models::NotificationKind::Favourite);
        like.status->content = QStringLiteral("<p>") + QString(300, u'x') + QStringLiteral("</p>");
        p = DesktopNotifier::present(like, {});
        QVERIFY(!p.urgent);
        QCOMPARE(p.body.size(), 200);
        QVERIFY(p.body.endsWith(QChar(0x2026)));

        const models::Notification follow =
            note(QStringLiteral("11"), models::NotificationKind::Follow, 1, false);
        p = DesktopNotifier::present(follow, {});
        QCOMPARE(p.title, QStringLiteral("bob followed you"));
        QCOMPARE(p.body, QStringLiteral("@bob@other.example"));
        QCOMPARE(p.target, QStringLiteral("profile:2"));

        // A request is answered at the top of Activities.
        const models::Notification request =
            note(QStringLiteral("10"), models::NotificationKind::FollowRequest, 1, false);
        QCOMPARE(DesktopNotifier::targetOf(request), QStringLiteral("activities"));
    }

    void nextcloudKindsHaveWordsAndAKind()
    {
        models::Notification n = note(QStringLiteral("12"), models::NotificationKind::Unknown);
        n.kindRaw = QStringLiteral("story:react");
        QCOMPARE(notificationSummary(n), QStringLiteral("bob reacted to your short"));
        QCOMPARE(DesktopNotifier::kindOf(n), QStringLiteral("likes"));
        n.kindRaw = QStringLiteral("tagged");
        QCOMPARE(notificationSummary(n), QStringLiteral("bob tagged you in a photo"));
        QCOMPARE(DesktopNotifier::kindOf(n), QStringLiteral("mentions"));
        n.kindRaw = QStringLiteral("annual_report");
        QCOMPARE(notificationSummary(n), QStringLiteral("Your year in review is ready"));
        QCOMPARE(DesktopNotifier::kindOf(n), QStringLiteral("server"));
        n.kindRaw = QStringLiteral("bluesky:starterpack_joined");
        QCOMPARE(notificationSummary(n),
                 QStringLiteral("bob joined Bluesky with your starter pack"));
        QCOMPARE(DesktopNotifier::kindOf(n), QStringLiteral("follows"));
        n.kindRaw = QStringLiteral("something:new");
        QCOMPARE(notificationSummary(n), QStringLiteral("bob did something"));
    }

    void eventsWithoutAPostAreNamedAndLeadSomewhere()
    {
        using K = models::NotificationKind;
        auto event = [](K kind) { return note(QStringLiteral("12"), kind, 1, false); };
        QCOMPARE(notificationSummary(event(K::FollowRequest)), QStringLiteral("bob requested to follow you"));

        models::Notification warned = event(K::ModerationWarning);
        QCOMPARE(notificationSummary(warned), QStringLiteral("You received a moderation warning"));
        QVERIFY(notificationDetail(warned).isEmpty());   // Nextcloud Social says no more
        QCOMPARE(DesktopNotifier::present(warned, {}).body, QString());   // not one's own handle
        warned.warning = models::AccountWarning{QStringLiteral("3"), QStringLiteral("silence"),
                                                QStringLiteral("Please stop"), {}};
        QCOMPARE(notificationDetail(warned), QStringLiteral("Your account has been limited."));
        QCOMPARE(notificationOpens(warned), QStringLiteral("warning"));
        QCOMPARE(DesktopNotifier::present(warned, {}).target, QStringLiteral("activities"));

        models::Notification severed = event(K::SeveredRelationships);
        severed.severance = models::SeveranceEvent{QStringLiteral("domain_block"),
                                                   QStringLiteral("gone.example"), 2, 5};
        QCOMPARE(notificationSummary(severed), QStringLiteral("Some of your follow relationships were severed"));
        QCOMPARE(DesktopNotifier::present(severed, {}).body,
                 QStringLiteral("A moderator blocked gone.example. Followers removed: 2. Follows removed: 5."));
        QCOMPARE(notificationOpens(severed), QStringLiteral("severed"));

        models::Notification report = event(K::AdminReport);
        QCOMPARE(notificationSummary(report), QStringLiteral("bob filed a report"));
        report.report = models::ReportNotice{QStringLiteral("5"), QStringLiteral("Spam"), QStringLiteral("Mallory")};
        QCOMPARE(notificationSummary(report), QStringLiteral("bob reported Mallory"));
        QCOMPARE(notificationDetail(report), QStringLiteral("Spam"));
        QCOMPARE(DesktopNotifier::targetOf(report), QStringLiteral("report"));

        models::Notification year = event(K::Unknown);
        year.kindRaw = QStringLiteral("annual_report");
        year.year = 2026;
        QCOMPARE(notificationSummary(year), QStringLiteral("Your 2026 in review is ready"));
        QCOMPARE(DesktopNotifier::targetOf(year), QStringLiteral("year"));
    }

    void aGroupsSizeIsLeftOutWithoutTheNumbers()
    {
        models::Notification group = note(QStringLiteral("12"), models::NotificationKind::Favourite);
        group.groupCount = 5;
        QCOMPARE(notificationSummary(group), QStringLiteral("bob and 4 others favorited your post"));
        QCOMPARE(notificationSummary(group, false), QStringLiteral("bob and others favorited your post"));
    }

    // ---- G78: filters, in Activities and on the desktop ------------------

    static models::FilterV2 filterFor(const QString& word, models::FilterAction action)
    {
        models::FilterV2 f;
        f.id = word;
        f.title = QStringLiteral("About ") + word;
        f.action = action;
        f.contexts = {models::FilterContext::Notifications};
        f.keywords = {{QStringLiteral("1"), word, false}};
        return f;
    }

    void aFilteredPostIsNotReadOutByActivities()
    {
        NotificationModel model;
        model.setNotifications({note(QStringLiteral("12"), models::NotificationKind::Mention),
                                note(QStringLiteral("11"), models::NotificationKind::Favourite),
                                note(QStringLiteral("10"), models::NotificationKind::Follow, 1, false)});
        const auto excerpt = [&model](int row) {
            return model.data(model.index(row), NotificationModel::StatusExcerptRole).toString();
        };
        model.setFilters({filterFor(QStringLiteral("post 12"), models::FilterAction::Hide),
                          filterFor(QStringLiteral("post 11"), models::FilterAction::Warn)});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(excerpt(0), QStringLiteral("Filtered: About post 11"));
        // A filter for the timelines alone says nothing here.
        models::FilterV2 elsewhere = filterFor(QStringLiteral("post"), models::FilterAction::Hide);
        elsewhere.contexts = {models::FilterContext::HomeTimeline};
        model.setFilters({elsewhere});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(excerpt(0), QStringLiteral("Hello from post 12"));
        // Nor does a content warning give away what it covers.
        models::Notification covered = note(QStringLiteral("13"), models::NotificationKind::Mention);
        covered.status->spoilerText = QStringLiteral("Food");
        model.mergeNewest({covered});
        QCOMPARE(excerpt(0), QStringLiteral("Food"));
    }

    void aFilteredPostIsNotReadOutByABanner()
    {
        NotifierInput in = baseInput({note(QStringLiteral("13"), models::NotificationKind::Mention),
                                      note(QStringLiteral("12"), models::NotificationKind::Mention),
                                      note(QStringLiteral("11"), models::NotificationKind::Mention)});
        in.filters = {filterFor(QStringLiteral("post 13"), models::FilterAction::Hide),
                      filterFor(QStringLiteral("post 12"), models::FilterAction::Warn)};
        // One this app has not read yet: the server's verdict comes with the post.
        in.page.last().status->filtered = {filterFor(QStringLiteral("x"), models::FilterAction::Hide)};
        const NotifierDecision d = DesktopNotifier::decide(in);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("12")});
        QCOMPARE(d.post.first().body, QStringLiteral("Filtered: About post 12"));
        QCOMPARE(d.settled.size(), 3);   // never raised later either
    }

    // ---- G67: the rows ---------------------------------------------------

    void aPollAddsRowsWithoutResettingTheList()
    {
        NotificationModel model;
        model.setNotifications({note(QStringLiteral("12"), models::NotificationKind::Mention),
                                note(QStringLiteral("11"), models::NotificationKind::Favourite),
                                note(QStringLiteral("10"), models::NotificationKind::Mention)});
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserts(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy moves(&model, &QAbstractItemModel::rowsMoved);

        models::Notification grown = note(QStringLiteral("10"), models::NotificationKind::Mention);
        grown.newestId = QStringLiteral("15");
        grown.groupCount = 2;
        model.mergeNewest({note(QStringLiteral("14"), models::NotificationKind::Mention),
                           note(QStringLiteral("13"), models::NotificationKind::Favourite),
                           grown});
        QCOMPARE(resets.count(), 0);
        QCOMPARE(inserts.count(), 2);
        QCOMPARE(moves.count(), 1);   // the group that grew came to the top
        QStringList order;
        for (int i = 0; i < model.rowCount(); ++i) {
            order.append(model.data(model.index(i), NotificationModel::IdRole).toString());
        }
        QCOMPARE(order, (QStringList{QStringLiteral("14"), QStringLiteral("13"),
                                     QStringLiteral("10"), QStringLiteral("12"),
                                     QStringLiteral("11")}));
        QCOMPARE(model.data(model.index(2), NotificationModel::GroupCountRole).toInt(), 2);
    }

    void rowsKnowWhatTheyOpenAndWhoIsInThem()
    {
        NotificationModel model;
        models::Notification group = note(QStringLiteral("12"), models::NotificationKind::Favourite);
        group.isGroup = true;
        group.groupCount = 5;
        group.sampleAccounts.append(person(QStringLiteral("3"), QStringLiteral("carol")));
        model.setNotifications({note(QStringLiteral("13"), models::NotificationKind::Mention),
                                group,
                                note(QStringLiteral("11"), models::NotificationKind::Follow, 1,
                                     false)});
        const auto at = [&model](int row, int role) { return model.data(model.index(row), role); };
        QCOMPARE(at(0, NotificationModel::OpensRole).toString(), QStringLiteral("status"));
        QVERIFY(at(0, NotificationModel::CanMuteRole).toBool());
        QVERIFY(!at(1, NotificationModel::CanMuteRole).toBool());
        QCOMPARE(at(1, NotificationModel::GroupKeyRole).toString(), QStringLiteral("12"));
        QCOMPARE(at(1, NotificationModel::OthersRole).toInt(), 4);
        QCOMPARE(at(2, NotificationModel::OpensRole).toString(), QStringLiteral("profile"));
        QCOMPARE(at(2, NotificationModel::AccountIdRole).toString(), QStringLiteral("2"));
        QCOMPARE(at(2, NotificationModel::GroupKeyRole).toString(), QString());
        QCOMPARE(at(0, NotificationModel::DayRole).toString(), QStringLiteral("Today"));
    }

    void daysAreTheWebAppsBuckets()
    {
        const QDateTime now(QDate(2026, 12, 14), QTime(12, 0));
        QCOMPARE(NotificationModel::dayOf(now.addSecs(-3600), now), QStringLiteral("today"));
        QCOMPARE(NotificationModel::dayOf(now.addDays(-1), now), QStringLiteral("week"));
        QCOMPARE(NotificationModel::dayOf(now.addDays(-6), now), QStringLiteral("week"));
        QCOMPARE(NotificationModel::dayOf(now.addDays(-7), now), QStringLiteral("earlier"));
        QCOMPARE(NotificationModel::dayOf({}, now), QStringLiteral("earlier"));
    }

    // ---- G65 end to end --------------------------------------------------

    void aPollRaisesWhatIsNewOnceEvenAcrossARestart()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("2"));
        startSignedIn(4);
        QTRY_COMPARE(system_->posted.size(), 2);
        QCOMPARE(keys(system_->posted), (QStringList{QStringLiteral("3"), QStringLiteral("4")}));
        QCOMPARE(system_->posted.back().title, QStringLiteral("bob mentioned you"));

        session_->refreshNotifications();
        QTest::qWait(50);
        QCOMPARE(system_->posted.size(), 2);

        server_->setNotificationCount(5);
        session_->refreshNotifications();
        QTRY_COMPARE(system_->posted.size(), 3);
        QCOMPARE(system_->posted.back().key, QStringLiteral("5"));

        // A restart remembers what it raised.
        stop();
        start();
        QTRY_COMPARE(notifications_->rowCount(), 5);
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        session_->refreshNotifications();
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());
    }

    void theFirstSignInRaisesNothingOld()
    {
        server_->setNotificationCount(3);
        server_->setNotificationTime(QDateTime::currentDateTimeUtc().addSecs(-7200));
        server_->setTimeline({1});
        seedAccount(60);   // signed in a minute ago; the notifications are older
        start();
        QTRY_COMPARE(notifications_->rowCount(), 3);
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());
    }

    void readingActivitiesInFrontRaisesNothing()
    {
        server_->setTimeline({1});
        seedAccount();
        start();
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        appActive_ = true;
        session_->setNotificationsVisible(true);
        server_->setNotificationCount(2);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 2);
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());
    }

    void aClickOpensThePostThePersonOrActivities()
    {
        startSignedIn(2);
        QSignalSpy shown(desktop_.get(), &DesktopController::showWindowRequested);
        QSignalSpy activities(desktop_.get(), &DesktopController::activitiesRequested);

        system_->click(QStringLiteral("status:2"));
        QCOMPARE(shown.count(), 1);
        // The post a notification carries paints at once.
        QCOMPARE(thread_->focusedStatusId(), QStringLiteral("2"));

        server_->clearLog();
        system_->click(QStringLiteral("profile:2"));
        QTRY_VERIFY(!server_->requestsTo("GET", QStringLiteral("/api/v1/accounts/2")).isEmpty());

        system_->click(QStringLiteral("activities"));
        QCOMPARE(activities.count(), 1);
        QCOMPARE(shown.count(), 3);
    }

    void aClickAnswersForTheAccountItCameFor()
    {
        seedAccount();
        const QString alice = accountId_;
        {
            store::Database db(store::Database::defaultFilePath());
            QVERIFY(db.open());
            store::AccountRepository accounts(db);
            store::StoredAccount bob = *accounts.byId(alice);
            bob.id.clear();
            bob.handle = QStringLiteral("bob@cloud.example");
            bob.serverAccountId = QStringLiteral("2");
            accountId_ = accounts.upsert(bob);
            credentials_->store(
                QString::fromLatin1(platform::CredentialStore::kTokenService), accountId_,
                QStringLiteral("token-bob"));
        }
        server_->setAccountForToken(QStringLiteral("token-bob"), QStringLiteral("2"),
                                    QStringLiteral("bob"));
        server_->setTimeline({1, 2, 3});
        server_->setNotificationCount(1);
        start();
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        QTRY_COMPARE(notifications_->rowCount(), 1);
        QTRY_VERIFY(!system_->posted.isEmpty());
        const QString address = system_->posted.last().target;
        QCOMPARE(DesktopNotifier::accountAndTarget(address).first, alice);

        session_->switchAccount(accountId_);
        QCOMPARE(session_->accountKey(), accountId_);
        system_->click(address);
        QCOMPARE(session_->accountKey(), alice);
        QCOMPARE(session_->openThreadId(), QStringLiteral("1"));

        // Signed out since: the window comes up, and nobody else's post.
        session_->switchAccount(accountId_);
        session_->removeAccount(alice);
        system_->click(address);
        QCOMPARE(session_->accountKey(), accountId_);
        QVERIFY(session_->openThreadId().isEmpty());
    }

    // ---- The digest and the hourly bundle --------------------------------

    void digestHoursAreLocalAndWrapTheDay()
    {
        DeliveryPlan plan;
        plan.digest = true;
        plan.digestHours = {18, 8};
        const QDate day(2026, 12, 22);
        const auto at = [](const QDate& d, int h, int m = 0) {
            return QDateTime(d, QTime(h, m)).toUTC();
        };
        QCOMPARE(NotificationDelivery::nextDigest(plan, at(day, 7)), at(day, 8));
        QCOMPARE(NotificationDelivery::nextDigest(plan, at(day, 8)), at(day, 18));
        QCOMPARE(NotificationDelivery::nextDigest(plan, at(day, 19)), at(day.addDays(1), 8));
        // Never delivered: not due, whatever the hour.
        QVERIFY(!NotificationDelivery::digestDue(plan, at(day, 9)));
        plan.lastDigest = at(day, 7, 30);
        QVERIFY(!NotificationDelivery::digestDue(plan, at(day, 7, 59)));
        QVERIFY(NotificationDelivery::digestDue(plan, at(day, 8)));
        plan.lastDigest = at(day, 8);
        QVERIFY(!NotificationDelivery::digestDue(plan, at(day, 17)));
        // The computer slept over it.
        plan.lastDigest = at(day.addDays(-1), 18);
        QVERIFY(NotificationDelivery::digestDue(plan, at(day, 11)));
    }

    void aDigestHoldsAllButMentionsAndSaysItInOne()
    {
        using K = models::NotificationKind;
        const QDateTime now(QDate(2026, 12, 22), QTime(7, 0));
        QList<models::Notification> page{note(QStringLiteral("14"), K::Reblog),
                                         note(QStringLiteral("13"), K::Mention),
                                         note(QStringLiteral("12"), K::Favourite),
                                         note(QStringLiteral("11"), K::Follow, 1, false)};
        for (auto& n : page) {
            n.createdAt = now.addSecs(-20 * 3600);   // older than 12 hours, and on time
        }
        page[2].groupCount = 5;
        NotifierInput in = baseInput(page);
        in.now = now;
        in.accountAddedAt = now.addDays(-30);
        in.delivery.digest = true;
        in.delivery.lastDigest = now.addDays(-1).addSecs(3600);
        NotifierDecision d = DesktopNotifier::decide(in);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("13")});
        QCOMPARE(ids(d.settled), QStringList{QStringLiteral("13")});
        QCOMPARE(d.held, 3);
        QCOMPARE(d.waiting.size(), 3);
        QCOMPARE(d.nextDue, now.addSecs(3600));
        QVERIFY(!d.digestDelivered);

        // Eight o'clock. Three of the five likes had been raised before.
        in.now = now.addSecs(3600);
        in.page = d.waiting;
        in.raised.insert(QStringLiteral("12"), 3);
        d = DesktopNotifier::decide(in);
        QVERIFY(d.digestDelivered);
        QCOMPARE(d.post.size(), 1);
        QCOMPARE(d.post.first().title, QStringLiteral("4 notifications"));
        // The singular is the English catalogue's, which is not loaded here.
        QCOMPARE(d.post.first().body, QStringLiteral("2 favorites · 1 boosts · 1 follows"));
        QCOMPARE(d.post.first().target, QStringLiteral("activities"));
        QVERIFY(!d.post.first().urgent);
        QCOMPARE(d.settled.size(), 3);
        in.showCounts = false;
        QCOMPARE(DesktopNotifier::decide(in).post.first().body,
                 QStringLiteral("Favorites · Boosts · Follows"));

        // Quiet hours go first: the digest waits for them to end.
        in.quiet = true;
        d = DesktopNotifier::decide(in);
        QVERIFY(d.post.isEmpty());
        QVERIFY(!d.digestDelivered);
        QCOMPARE(d.waiting.size(), 3);
    }

    void applauseIsBundledByTheHour()
    {
        using K = models::NotificationKind;
        NotifierInput in = baseInput({note(QStringLiteral("14"), K::Reblog),
                                      note(QStringLiteral("13"), K::FollowRequest),
                                      note(QStringLiteral("12"), K::Favourite)});
        in.delivery.hourly = true;
        in.delivery.lastBundle = in.now.addSecs(-1800);
        NotifierDecision d = DesktopNotifier::decide(in);
        QCOMPARE(keys(d.post), QStringList{QStringLiteral("13")});
        QCOMPARE(d.waiting.size(), 2);
        QCOMPARE(d.nextDue, in.now.addSecs(1800));

        in.delivery.lastBundle = in.now.addSecs(-3600);
        in.page = d.waiting;
        d = DesktopNotifier::decide(in);
        QVERIFY(d.bundleDelivered);
        QCOMPARE(d.post.size(), 1);
        QCOMPARE(d.post.first().body, QStringLiteral("1 favorites · 1 boosts"));

        // One alone is said as itself.
        in.page = {note(QStringLiteral("15"), K::Favourite)};
        QCOMPARE(DesktopNotifier::decide(in).post.first().key, QStringLiteral("15"));
        QCOMPARE(DesktopNotifier::decide(in).post.first().body, QStringLiteral("Hello from post 15"));
    }

    void theDigestComesAtItsHourAndSurvivesARestart()
    {
        QDateTime now(QDate::currentDate().addDays(1), QTime(6, 0));
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("0"));
        for (int i = 1; i <= 3; ++i) {
            server_->setNotificationKind(i, QStringLiteral("favourite"));
        }
        server_->setNotificationTime(now.addSecs(-600));
        server_->setTimeline({1});
        seedAccount();
        start();
        QTRY_VERIFY(session_->signedIn());
        desktop_->setClock([&now] { return now; });
        session_->settings()->setNotificationDigest(true);
        server_->setNotificationCount(3);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 3);
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());

        stop();
        start();
        desktop_->setClock([&now] { return now; });
        now = now.addSecs(2 * 3600 + 60);
        QTRY_VERIFY(session_->notificationsMarkerKnown());
        QTRY_COMPARE(notifications_->rowCount(), 3);
        session_->refreshNotifications();
        QTRY_COMPARE(system_->posted.size(), 1);
        QCOMPARE(system_->posted.first().title, QStringLiteral("3 notifications"));
        session_->refreshNotifications();
        QTest::qWait(50);
        QCOMPARE(system_->posted.size(), 1);
    }

    void digestHoursAreOneToFour()
    {
        start();
        SettingsController* s = session_->settings();
        QCOMPARE(s->digestHours(), QList<int>{8});
        s->removeLastDigestHour();
        QCOMPARE(s->digestHours().size(), 1);
        for (int i = 0; i < 6; ++i) {
            s->addDigestHour();
        }
        QCOMPARE(s->digestHours(), (QList<int>{8, 10, 12, 14}));
        s->setDigestHour(1, 20);
        stop();
        start();
        QCOMPARE(session_->settings()->digestHours(), (QList<int>{8, 20, 12, 14}));
    }

    // ---- The buttons on a notification -----------------------------------

    void theButtonsFitTheNotification()
    {
        const auto named = [](const platform::DesktopNotification& n) {
            QStringList out;
            for (const auto& a : n.actions) {
                out.append(a.id);
            }
            return out;
        };
        models::Notification mention = note(QStringLiteral("12"), models::NotificationKind::Mention);
        mention.status->visibilityRaw = QStringLiteral("public");
        QCOMPARE(named(DesktopNotifier::present(mention, {})),
                 (QStringList{QStringLiteral("reply"), QStringLiteral("favourite"),
                              QStringLiteral("boost"), QStringLiteral("read")}));
        QVERIFY(DesktopNotifier::present(mention, {}).actions.first().textInput);
        // A post only its people can read cannot be boosted.
        for (const char* closed : {"private", "direct"}) {
            mention.status->visibilityRaw = QString::fromLatin1(closed);
            QCOMPARE(named(DesktopNotifier::present(mention, {})),
                     (QStringList{QStringLiteral("reply"), QStringLiteral("favourite"),
                                  QStringLiteral("read")}));
        }
        const auto like = note(QStringLiteral("13"), models::NotificationKind::Favourite);
        QCOMPARE(named(DesktopNotifier::present(like, {})), QStringList{QStringLiteral("read")});
        const auto summary = DesktopNotifier::summary({mention, like}, {});
        QCOMPARE(named(summary), QStringList{QStringLiteral("read")});
        QCOMPARE(NotificationSubject::fromPayload(summary.payload).newestId, QStringLiteral("13"));

        // Every set there is was announced to the system.
        start();
        for (const auto& n : {DesktopNotifier::present(mention, {}), summary}) {
            QVERIFY(system_->prepared.contains(n.actions));
        }
    }

    void aReplyKeepsToItsPost()
    {
        models::Status s = *note(QStringLiteral("12"), models::NotificationKind::Mention).status;
        s.account = person(QStringLiteral("2"), QStringLiteral("bob"));
        s.visibilityRaw = QStringLiteral("private");
        s.spoilerText = QStringLiteral("Food");
        s.sensitive = true;
        models::Mention me;
        me.id = QStringLiteral("1");
        me.acct = QStringLiteral("alice");
        models::Mention carol;
        carol.id = QStringLiteral("3");
        carol.acct = QStringLiteral("carol@c.example");
        s.mentions = {me, carol};
        QJsonObject p = NotificationResponder::replyPayload(QStringLiteral("  Yes! "), s,
                                                            QStringLiteral("1"),
                                                            QStringLiteral("public"));
        QCOMPARE(p.value(u"status").toString(),
                 QStringLiteral("@bob@other.example @carol@c.example Yes!"));
        QCOMPARE(p.value(u"visibility").toString(), QStringLiteral("private"));
        QCOMPARE(p.value(u"spoiler_text").toString(), QStringLiteral("Food"));
        QCOMPARE(p.value(u"sensitive").toBool(), true);
        QCOMPARE(p.value(u"in_reply_to_id").toString(), s.id);
        // The account's own choice, where that is the more private one; and
        // nobody twice.
        s.visibilityRaw = QStringLiteral("public");
        p = NotificationResponder::replyPayload(QStringLiteral("@Bob@other.example yes"), s,
                                                QStringLiteral("1"), QStringLiteral("unlisted"));
        QCOMPARE(p.value(u"visibility").toString(), QStringLiteral("unlisted"));
        QCOMPARE(p.value(u"status").toString(),
                 QStringLiteral("@carol@c.example @Bob@other.example yes"));
    }

    void theButtonsWorkWithoutAWindow()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("1"));
        startSignedIn(2);   // 2 is a mention
        QTRY_COMPARE(system_->posted.size(), 1);
        const platform::DesktopNotification n = system_->posted.first();
        const NotificationSubject subject = NotificationSubject::fromPayload(n.payload);
        QCOMPARE(subject.accountId, accountId_);
        QCOMPARE(subject.target, n.target);
        QSignalSpy shown(desktop_.get(), &DesktopController::showWindowRequested);
        server_->clearLog();

        system_->press(n, "favourite");
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/%1/favourite").arg(subject.statusId)).size(), 1);
        system_->press(n, "boost");
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/%1/reblog").arg(subject.statusId)).size(), 1);

        system_->press(n, "reply", QStringLiteral("Thank you"));
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).size(), 1);
        const auto sent = server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).first();
        const QJsonObject body = QJsonDocument::fromJson(sent.body).object();
        QVERIFY(body.value(u"status").toString().endsWith(QStringLiteral("Thank you")));
        QCOMPARE(body.value(u"in_reply_to_id").toString(), subject.statusId);
        QVERIFY(!sent.idempotencyKey.isEmpty());

        system_->press(n, "read");
        QTRY_COMPARE(server_->marker(QStringLiteral("notifications")), QStringLiteral("2"));
        QTRY_COMPARE(session_->notificationsMarker(), QStringLiteral("2"));
        // Pressed again, or on an older one: the marker never goes back.
        server_->clearLog();
        system_->press(n, "read");
        QTest::qWait(50);
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v1/markers")).isEmpty());
        QCOMPARE(shown.count(), 0);
        QCOMPARE(system_->posted.size(), 1);

        // Nowhere to type: the thread opens instead.
        system_->press(n, "reply");
        QCOMPARE(shown.count(), 1);
        QCOMPARE(thread_->focusedStatusId(), subject.statusId);
    }

    void aButtonActsAsTheAccountItsNotificationCameFor()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("1"));
        startSignedIn(2);
        QTRY_COMPARE(system_->posted.size(), 1);
        platform::DesktopNotification n = system_->posted.first();
        // The same notification, had it come for somebody else on this
        // computer.
        QString other;
        {
            store::StoredAccount b;
            b.instanceHost = kHost;
            b.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
            b.handle = QStringLiteral("bea@cloud.example");
            b.serverAccountId = QStringLiteral("7");
            b.capabilities.apiBase = b.apiBase;
            other = session_->accountRepository()->upsert(b);
        }
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService), other,
                            QStringLiteral("bea-token"));
        server_->setAccountForToken(QStringLiteral("bea-token"), QStringLiteral("7"),
                                    QStringLiteral("bea"));
        NotificationSubject subject = NotificationSubject::fromPayload(n.payload);
        subject.accountId = other;
        n.payload = subject.toPayload();
        server_->clearLog();
        system_->press(n, "favourite");
        system_->press(n, "reply", QStringLiteral("Hi"));
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses")).size(), 1);
        for (const QString& path : {QStringLiteral("/favourite"), QStringLiteral("/api/v1/statuses")}) {
            QCOMPARE(server_->requestsTo("POST", path).first().authorization,
                     QByteArray("Bearer bea-token"));
        }
        QCOMPARE(session_->accountKey(), accountId_);

        // Signed out since: nothing is sent as whoever is left.
        subject.accountId = QStringLiteral("gone");
        n.payload = subject.toPayload();
        server_->clearLog();
        system_->press(n, "favourite");
        QTest::qWait(50);
        QVERIFY(server_->requestLog().isEmpty());
    }

    void anUnsentReplyIsHandedBackAndKept()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("1"));
        startSignedIn(2);
        QTRY_COMPARE(system_->posted.size(), 1);
        const platform::DesktopNotification n = system_->posted.first();
        server_->setFailPosting(true);
        system_->press(n, "reply", QStringLiteral("Do not lose me"));
        QTRY_COMPARE(system_->posted.size(), 2);
        QCOMPARE(system_->posted.back().title, QStringLiteral("Your reply wasn't sent"));
        QVERIFY(system_->posted.back().body.contains(QStringLiteral("Do not lose me")));
        QCOMPARE(system_->posted.back().target, n.target);
        const auto drafts = session_->draftRepository()->drafts(accountId_);
        QCOMPARE(drafts.size(), 1);
        QVERIFY(drafts.first().body.endsWith(QStringLiteral("Do not lose me")));
        QCOMPARE(drafts.first().inReplyToId,
                 NotificationSubject::fromPayload(n.payload).statusId);
        QVERIFY(!drafts.first().queuedForSend);
        QVERIFY(!drafts.first().idempotencyKey.isEmpty());
    }

    void switchingOffAKindIsRememberedPerAccount()
    {
        startSignedIn(1);
        SettingsController* settings = session_->settings();
        settings->setNotificationKindEnabled(QStringLiteral("likes"), false);
        QVERIFY(!settings->enabledNotificationKinds().contains(QStringLiteral("likes")));
        settings->setQuietHours(true);
        settings->setQuietFrom(23);
        stop();
        start();
        QTRY_VERIFY(session_->signedIn());
        QVERIFY(!session_->settings()->enabledNotificationKinds().contains(QStringLiteral("likes")));
        QVERIFY(session_->settings()->quietHours());
        QCOMPARE(session_->settings()->quietFrom(), 23);
        QCOMPARE(session_->settings()->quietTo(), 7);
    }

    // ---- G66: the tray ---------------------------------------------------

    void theTrayMenuPausesAndResumes()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("1"));
        startSignedIn(1);
        QVERIFY(tray_->menuIds().contains(QStringLiteral("pause")));
        tray_->choose(QStringLiteral("pause"));
        QVERIFY(desktop_->paused());
        QVERIFY(desktop_->pausedText().startsWith(QStringLiteral("Notifications resume at ")));
        QVERIFY(tray_->menuIds().contains(QStringLiteral("resume")));

        server_->setNotificationCount(2);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 2);
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());

        // What waited and is still unread arrives when the pause ends.
        tray_->choose(QStringLiteral("resume"));
        QVERIFY(!desktop_->paused());
        QCOMPARE(keys(system_->posted), QStringList{QStringLiteral("2")});

        QSignalSpy quit(desktop_.get(), &DesktopController::quitRequested);
        tray_->choose(QStringLiteral("quit"));
        QCOMPARE(quit.count(), 1);
        QSignalSpy compose(desktop_.get(), &DesktopController::composeRequested);
        tray_->choose(QStringLiteral("newPost"));
        QCOMPARE(compose.count(), 1);
    }

    void focusHidesTheNumbersAndHoldsNotificationsUntilItIsOff()
    {
        // G91 — one switch: no numbers, no boosts, notifications held.
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("1"));
        startSignedIn(1);
        SettingsController* prefs = session_->settings();
        QVERIFY(!prefs->showCounts());   // the default
        prefs->setShowCounts(true);
        QVERIFY(prefs->showBoosts());

        desktop_->setFocusMode(true);
        QVERIFY(desktop_->focusMode());
        QVERIFY(desktop_->paused());
        QCOMPARE(desktop_->pausedText(), QStringLiteral("Notifications wait while Focus is on"));
        QVERIFY(!prefs->showCounts());
        QVERIFY(!prefs->showBoosts());

        server_->setNotificationCount(2);
        session_->refreshNotifications();
        QTRY_COMPARE(notifications_->rowCount(), 2);
        QTest::qWait(50);
        QVERIFY(system_->posted.isEmpty());

        // Off again: what waited arrives, and the earlier choices come back.
        desktop_->setFocusMode(false);
        QVERIFY(!desktop_->paused());
        QCOMPARE(keys(system_->posted), QStringList{QStringLiteral("2")});
        QVERIFY(prefs->showCounts());
        QVERIFY(prefs->showBoosts());
    }

    void focusIsNotWrittenToTheAccount()
    {
        seedAccount(3600, [](models::ServerCapabilities& c) { c.softwareName = QStringLiteral("nextcloud social"); });
        start();
        QTRY_VERIFY(!server_->requestsTo("GET", QStringLiteral("/api/v1/social/counts")).isEmpty());
        QTRY_VERIFY(session_->settings()->showCounts());  // the GET is confirmed
        desktop_->setFocusMode(true);
        desktop_->setFocusMode(false);
        QTest::qWait(50);
        QVERIFY(server_->requestsTo("PATCH", QStringLiteral("/api/v1/social/counts")).isEmpty());
        // Asked for while Focus is on, the numbers come back; the account
        // had them on all the time.
        desktop_->setFocusMode(true);
        session_->settings()->setShowCounts(true);
        QVERIFY(session_->settings()->showCounts());
        QVERIFY(!session_->settings()->showBoosts());
        desktop_->setFocusMode(false);
        QTest::qWait(50);
        QVERIFY(server_->requestsTo("PATCH", QStringLiteral("/api/v1/social/counts")).isEmpty());
        session_->settings()->setShowCounts(false);
        QTRY_COMPARE(server_->requestsTo("PATCH", QStringLiteral("/api/v1/social/counts")).size(), 1);
    }

    void focusKeepsAChoiceMadeBeforeIt()
    {
        startSignedIn(1);
        session_->settings()->setShowCounts(false);
        desktop_->setFocusMode(true);
        desktop_->setFocusMode(false);
        QVERIFY(!session_->settings()->showCounts());   // it was off before Focus
        QVERIFY(session_->settings()->showBoosts());
    }

    void closingHidesToTheTrayAndSaysSoOnce()
    {
        startSignedIn(0);
        if (desktop_->closingKeepsRunning()) {
            // macOS: closing never quits, and there is nothing to say.
            QVERIFY(desktop_->keepRunningOnClose());
            QVERIFY(tray_->messages.isEmpty());
            return;
        }
        desktop_->setTrayShown(true);
        QVERIFY(desktop_->keepRunningOnClose());
        QVERIFY(desktop_->keepRunningOnClose());
        QCOMPARE(tray_->messages.size(), 1);
        desktop_->setCloseToTray(false);
        QVERIFY(!desktop_->keepRunningOnClose());
        desktop_->setCloseToTray(true);
        desktop_->setTrayShown(false);
        QVERIFY(!desktop_->keepRunningOnClose());
    }

    void thePopoverStaysOnScreenBesideTheIcon()
    {
        const auto placement = DesktopController::popoverPlacement(
            {QRect(0, 0, 1280, 800)}, {QRect(0, 24, 1280, 776)}, 0,
            QRect(500, 0, 22, 22), QPoint(511, 11), false, true, QSize(380, 500));
        QCOMPARE(placement.screenIndex, 0);
        QVERIFY(placement.geometry.top() >= 22);
        QVERIFY(placement.geometry.left() < 511 && placement.geometry.right() > 511);
    }

    void trayClickOnExternalWindowsMonitorOverridesStaleIconGeometry()
    {
        // Windows virtual desktops can contain logical-coordinate islands
        // at negative origins when displays have different scale factors.
        const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(-2560, -210, 1707, 960)};
        const QList<QRect> work = {QRect(0, 0, 1920, 1032), QRect(-2560, -210, 1707, 912)};
        const auto placement = DesktopController::popoverPlacement(
            screens, work, 0, QRect(1880, 1050, 22, 22), QPoint(-900, 725),
            true, false, QSize(380, 235));
        QCOMPARE(placement.screenIndex, 1);
        QCOMPARE(placement.geometry.size(), QSize(380, 235));
        QVERIFY(work[1].contains(placement.geometry));
        QVERIFY(placement.geometry.bottom() < 725);
        // Actual height, rather than a fixed 560 px, is used at the bottom.
        QCOMPARE(placement.geometry.bottom(), work[1].bottom() - 6);
    }

    void trayOverflowWithoutAnIconRectUsesTheClickMonitor()
    {
        const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(1920, 0, 1366, 768)};
        const QList<QRect> work = {QRect(0, 0, 1920, 1032), QRect(1920, 0, 1366, 720)};
        const auto placement = DesktopController::popoverPlacement(
            screens, work, 0, QRect(), QPoint(3160, 660), true, false, QSize(380, 280));
        QCOMPARE(placement.screenIndex, 1);
        QVERIFY(work[1].contains(placement.geometry));
        QCOMPARE(placement.geometry.bottom(), 653);
    }

    void sideTaskbarAndSmallWorkAreaAreRespected()
    {
        const QList<QRect> screens = {QRect(0, 0, 500, 330)};
        const QList<QRect> work = {QRect(40, 0, 460, 330)};
        const auto side = DesktopController::popoverPlacement(
            screens, work, 0, QRect(8, 160, 20, 20), QPoint(13, 169),
            true, false, QSize(380, 280));
        QVERIFY(work[0].contains(side.geometry));
        QCOMPARE(side.geometry.left(), 46);
        const auto small = DesktopController::popoverPlacement(
            {QRect(-400, -200, 200, 150)}, {QRect(-400, -200, 200, 150)}, 0,
            QRect(), QPoint(-300, -100), true, false, QSize(380, 560));
        QCOMPARE(small.geometry, QRect(-394, -194, 188, 138));
    }

    void nativePopoverWindowIsAssignedToTheChosenScreen()
    {
        startSignedIn(0);
        QWindow panel;
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        tray_->iconAt = QRect(screen.topLeft(), QSize(20, 20));
        const QRect bounds = desktop_->preparePopover(&panel, 380, 250);
        QCOMPARE(panel.screen(), QGuiApplication::primaryScreen());
        QVERIFY(screen.contains(bounds));
        QCOMPARE(panel.geometry(), bounds);
    }

    // ---- G114: the badge -------------------------------------------------

    void theBadgeIsTheUnreadCountUntilRead()
    {
        server_->setMarker(QStringLiteral("notifications"), QStringLiteral("2"));
        startSignedIn(5);
        QTRY_COMPARE(badge_->count(), 3);
        QCOMPARE(tray_->unread, 3);
        QCOMPARE(tray_->toolTip, QStringLiteral("Aloha Social, 3 unread"));
        QVERIFY(tray_->menuIds().contains(QStringLiteral("activities")));
        session_->markNotificationsRead();
        QTRY_COMPARE(badge_->count(), 0);
        QCOMPARE(tray_->toolTip, QStringLiteral("Aloha Social"));
        session_->signOut();
        QTRY_COMPARE(badge_->count(), 0);
    }

    void badgeLabels()
    {
        QCOMPARE(platform::BadgeService::label(0), QString());
        QCOMPARE(platform::BadgeService::label(7), QStringLiteral("7"));
        QCOMPARE(platform::BadgeService::label(140), QStringLiteral("99+"));
    }

    // ---- G64: follow requests -------------------------------------------

    void followRequestsAreAnsweredAndPutBackOnFailure()
    {
        server_->setFollowRequests(3);
        startSignedIn(0);
        QTRY_COMPARE(session_->followRequestCount(), 3);
        QSignalSpy toasts(session_.get(), &SessionController::toast);

        session_->acceptFollowRequest(QStringLiteral("60"));
        QCOMPARE(session_->followRequestCount(), 2);   // at once
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/follow_requests/60/authorize"))
                         .size(), 1);
        QTRY_COMPARE(toasts.count(), 1);
        QCOMPARE(toasts.back().front().toString(), QStringLiteral("Follow request accepted"));

        session_->rejectFollowRequest(QStringLiteral("61"));
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/follow_requests/61/reject"))
                         .size(), 1);
        QCOMPARE(server_->followRequestIds(), QStringList{QStringLiteral("62")});

        server_->setFailFollowRequests(true);
        session_->acceptFollowRequest(QStringLiteral("62"));
        QCOMPARE(session_->followRequestCount(), 0);
        QTRY_COMPARE(session_->followRequestCount(), 1);   // back, and said
        QTRY_COMPARE(toasts.back().front().toString(),
                     QStringLiteral("Failed to accept the follow request"));
    }

    void aFollowRequestIsAnsweredInItsRow()
    {
        // Not in the list at the top any more: the row still works.
        server_->setFollowRequests(0);
        server_->setNotificationKind(1, QStringLiteral("follow_request"));
        startSignedIn(1);
        QTRY_COMPARE(notifications_->rowCount(), 1);
        const auto answer = [this] {
            return notifications_->data(notifications_->index(0), NotificationModel::AnswerRole).toString();
        };
        server_->setFailFollowRequests(true);
        session_->rejectFollowRequest(QStringLiteral("2"));
        QCOMPARE(answer(), QStringLiteral("sending"));
        QTRY_COMPARE(answer(), QString());
        server_->setFailFollowRequests(false);
        session_->acceptFollowRequest(QStringLiteral("2"));
        QTRY_COMPARE(answer(), QStringLiteral("accepted"));
    }

    void aNewRequestInActivitiesReadsTheListAgain()
    {
        server_->setFollowRequests(1);
        server_->setNotificationKind(3, QStringLiteral("follow_request"));
        server_->setNotificationKind(5, QStringLiteral("follow_request"));
        startSignedIn(3);
        QTRY_COMPARE(session_->followRequestCount(), 1);
        server_->setFollowRequests(2);
        server_->setNotificationCount(5);
        session_->refreshNotifications();
        QTRY_COMPARE(session_->followRequestCount(), 2);
    }

    void theFollowRequestsMenuItemIsBack()
    {
        bool found = false;
        for (const platform::ActionSpec& spec : platform::ActionTable::forMenu(QStringLiteral("Account"))) {
            found = found || spec.id == QLatin1String("account.requests");
        }
        QVERIFY(found);
        startSignedIn(0);
        QVERIFY(session_->actionEnabled(QStringLiteral("account.requests")));
        session_->signOut();
        QVERIFY(!session_->actionEnabled(QStringLiteral("account.requests")));
    }

    // ---- G67: everyone in a group, muting from a row ---------------------

    void everyoneInAGroupedActivity()
    {
        server_->setNotificationGroupSize(2, 3);
        server_->setNotificationCount(2);
        server_->setTimeline({1});
        seedAccount(3600, [](models::ServerCapabilities& c) { c.groupedNotifications = true; });
        start();
        QTRY_COMPARE(notifications_->rowCount(), 2);
        QCOMPARE(notifications_->data(notifications_->index(0), NotificationModel::GroupKeyRole)
                     .toString(), QStringLiteral("group-2"));
        QSignalSpy requested(session_.get(), &SessionController::interactionsRequested);
        session_->openGroupAccounts(QStringLiteral("group-2"));
        QCOMPARE(requested.count(), 1);
        QCOMPARE(session_->interactionsKind(), QStringLiteral("group"));
        QTRY_COMPARE(session_->interactions()->rowCount(), 3);
    }

    void aMentionsConversationIsMutedFromItsRow()
    {
        startSignedIn(2);
        // Post 2 is known only from Activities.
        QVERIFY(!notifications_->data(notifications_->index(0), NotificationModel::MutedRole).toBool());
        session_->toggleMuteConversation(QStringLiteral("2"));
        QTRY_VERIFY(notifications_->data(notifications_->index(0), NotificationModel::MutedRole)
                        .toBool());
        QCOMPARE(server_->requestsTo("POST", QStringLiteral("/api/v1/statuses/2/mute")).size(), 1);
    }

    // ---- G116: the login entries, as files --------------------------------

    void theXdgEntryIsWrittenAndRemoved()
    {
        QTemporaryDir config;
        const QString dir = config.filePath(QStringLiteral("autostart"));
        platform::XdgAutostart autostart(dir, QStringLiteral("/opt/Aloha Social/alohasocial"));
        QCOMPARE(autostart.state(), platform::AutostartService::State::Off);
        QVERIFY(autostart.setEnabled(true));
        QCOMPARE(autostart.state(), platform::AutostartService::State::On);
        QFile file(dir + QStringLiteral("/com.nextcloud.AlohaSocial.desktop"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(file.readAll());
        QVERIFY(content.startsWith(QStringLiteral("[Desktop Entry]\nType=Application\n")));
        QVERIFY(content.contains(
            QStringLiteral("Exec=\"/opt/Aloha Social/alohasocial\" --background\n")));
        QVERIFY(content.contains(QStringLiteral("Name=Aloha Social\n")));
        file.close();
        QVERIFY(autostart.setEnabled(false));
        QVERIFY(!QFile::exists(file.fileName()));
        QCOMPARE(autostart.state(), platform::AutostartService::State::Off);
    }

    void execArgumentsAreQuotedAsTheSpecificationAsks()
    {
        QCOMPARE(platform::XdgAutostart::quoteArgument(QStringLiteral("/usr/bin/alohasocial")),
                 QStringLiteral("/usr/bin/alohasocial"));
        QCOMPARE(platform::XdgAutostart::quoteArgument(QStringLiteral("/a b/c")),
                 QStringLiteral("\"/a b/c\""));
        // A literal $ inside quotes is \$, and the key file doubles the
        // backslash.
        QCOMPARE(platform::XdgAutostart::quoteArgument(QStringLiteral("/x $y")),
                 QStringLiteral("\"/x \\\\$y\""));
    }

    void theRunKeyValueIsWrittenAndRemoved()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("run.ini"));
        platform::RegistryAutostart autostart(
            std::make_unique<QSettings>(ini, QSettings::IniFormat),
            QStringLiteral("C:/Program Files/Aloha Social/alohasocial.exe"));
        QVERIFY(autostart.setEnabled(true));
        QCOMPARE(autostart.state(), platform::AutostartService::State::On);
        QSettings check(ini, QSettings::IniFormat);
        QCOMPARE(check.value(QStringLiteral("AlohaSocial")).toString(),
                 platform::RegistryAutostart::command(
                     QStringLiteral("C:/Program Files/Aloha Social/alohasocial.exe")));
        QVERIFY(platform::RegistryAutostart::command(QStringLiteral("C:/a/b.exe"))
                    .endsWith(QStringLiteral("\" --background")));
        QVERIFY(autostart.setEnabled(false));
        QSettings again(ini, QSettings::IniFormat);
        QVERIFY(!again.contains(QStringLiteral("AlohaSocial")));
    }

    void aBareExecutableIsToldWhyOnMacOS()
    {
        // This test binary is not an .app: on macOS neither factory may touch
        // UNUserNotificationCenter or SMAppService, and both say why.
        if (platform::TrayService::style() != QLatin1String("menuBar")) {
            QSKIP("macOS only");
        }
        const auto notifications = platform::NotificationService::create(nullptr);
        QVERIFY(!notifications->available());
        QVERIFY(notifications->unavailableReason().contains(QStringLiteral("not an installed app")));
        const auto autostart = platform::AutostartService::create();
        QVERIFY(!autostart->available());
        QVERIFY(autostart->unavailableReason().contains(QStringLiteral("not an installed app")));
    }

    void startAtLoginGoesThroughTheService()
    {
        QTemporaryDir config;
        platform::XdgAutostart autostart(config.filePath(QStringLiteral("autostart")),
                                         QStringLiteral("/usr/bin/alohasocial"));
        startSignedIn(0);
        DesktopController::Services services;
        services.autostart = &autostart;
        services.tray = tray_.get();
        DesktopController desktop(session_.get(), notifications_.get(), services);
        QVERIFY(desktop.startAtLoginAvailable());
        QVERIFY(!desktop.startAtLogin());
        desktop.setStartAtLogin(true);
        QVERIFY(desktop.startAtLogin());
        QVERIFY(QFile::exists(autostart.filePath()));
        desktop.setStartAtLogin(false);
        QVERIFY(!QFile::exists(autostart.filePath()));

        platform::NullAutostart none(QStringLiteral("Not here."));
        services.autostart = &none;
        DesktopController without(session_.get(), notifications_.get(), services);
        QVERIFY(!without.startAtLoginAvailable());
        QCOMPARE(without.startAtLoginReason(), QStringLiteral("Not here."));
        // A login launch starts in the tray only where there is one to
        // bring it back from, and never on macOS.
        desktop.setTrayShown(true);
        QCOMPARE(desktop.startHidden(true), !desktop.closingKeepsRunning());
        QVERIFY(!desktop.startHidden(false));
    }

    void aShortcutTheDesktopRefusesLaterIsSaid()
    {
        startSignedIn(0);
        FakeShortcut shortcut;
        DesktopController::Services services;
        services.shortcut = &shortcut;
        DesktopController desktop(session_.get(), notifications_.get(), services);
        desktop.setGlobalShortcut(true);
        QVERIFY(shortcut.enabled);
        QVERIFY(!desktop.globalShortcutRefused());
        QSignalSpy changed(&desktop, &DesktopController::changed);
        shortcut.answer(false);
        QVERIFY(desktop.globalShortcutRefused());
        QCOMPARE(changed.count(), 1);

        desktop.setGlobalShortcut(false);
        QVERIFY(!desktop.globalShortcutRefused());
        desktop.setGlobalShortcut(true);
        shortcut.key = QStringLiteral("Super+N");
        shortcut.answer(true);
        QVERIFY(!desktop.globalShortcutRefused());
        QCOMPARE(desktop.globalShortcutKey(), QStringLiteral("Super+N"));
    }
};

QTEST_MAIN(TestDesktop)
#include "tst_Desktop.moc"
