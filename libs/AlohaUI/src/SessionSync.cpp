// SPDX-License-Identifier: GPL-3.0-or-later
//
// The parts of SessionController that keep what is on screen up to date and
// the cache in order: the stream, waking up, the notification pages, the
// database's health. The timeline's own paging is in SessionController.cpp.

#include "aloha/ui/SessionController.h"

#include "aloha/store/Maintenance.h"

#include <QJsonDocument>
#include <QSqlQuery>
#include <QThread>

namespace aloha::ui {

// ---- The database. 04 §5. --------------------------------------------------

void SessionController::openStore()
{
    db_ = std::make_unique<store::Database>(store::Database::defaultFilePath());
    QString error;
    bool open = db_->open(&error);
    if (!open) {
        qWarning("the cache could not be opened: %s", qPrintable(error));
        tellStoreProblem(db_->problem());
        // Everything works for this session, signing in included; it is not
        // there after a restart, which the notice says.
        open = db_->openInMemory(&error);
    } else if (db_->wasRecreated()) {
        storeNotice_ = db_->salvagedAccounts() > 0
            ? tr("The posts kept on this computer were damaged and are being loaded again. "
                 "Your accounts and drafts are still here.")
            : tr("The data kept on this computer was damaged and had to be started anew. "
                 "Sign in again to get your account back.");
    } else if (db_->isInMemory()) {
        tellStoreProblem(store::StoreProblem::Unavailable);
    }
    storeAvailable_ = open;
    if (!open) {
        return;
    }
    db_->setProblemHandler([this](store::StoreProblem problem) {
        // From whichever thread met it.
        QMetaObject::invokeMethod(this, [this, problem] { tellStoreProblem(problem); },
                                  Qt::QueuedConnection);
    });
    // Off the way to the first picture.
    QTimer::singleShot(60 * 1000, this, &SessionController::maintainStore);
}

void SessionController::tellStoreProblem(store::StoreProblem problem)
{
    QString notice;
    switch (problem) {
    case store::StoreProblem::None:
        return;
    case store::StoreProblem::Damaged:
        notice = tr("The posts kept on this computer are damaged. They are repaired the next "
                    "time you start Aloha Social.");
        break;
    case store::StoreProblem::NewerVersion:
        notice = tr("The data on this computer was written by a newer version of Aloha Social. "
                    "It is left alone, and nothing new is kept until you update the app.");
        break;
    case store::StoreProblem::DiskFull:
        notice = tr("The disk is full. New posts and drafts can't be kept until there is "
                    "space again.");
        break;
    case store::StoreProblem::Unavailable:
        notice = tr("Aloha Social can't write to its folder on this computer. Accounts, posts "
                    "and drafts are gone when you quit.");
        break;
    }
    if (storeNotice_ != notice) {
        storeNotice_ = notice;
        Q_EMIT storeNoticeChanged();
    }
}

void SessionController::dismissStoreNotice()
{
    if (!storeNotice_.isEmpty()) {
        storeNotice_.clear();
        Q_EMIT storeNoticeChanged();
    }
}

void SessionController::maintainStore()
{
    if (!storeAvailable_ || db_->isInMemory()
        || (maintenance_ != nullptr && maintenance_->isRunning())) {
        return;
    }
    store::CachePolicy policy;
    policy.shown.insert(store::CachePolicy::shownKey(accountId_, timelineKey_), shownLimit_);
    for (const FeedController* feed : std::as_const(feeds_)) {
        policy.shown.insert(store::CachePolicy::shownKey(accountId_, feed->timelineKey()),
                            feed->shownLimit());
    }
    maintenance_.reset(QThread::create([this, policy, db = db_.get()] {
        store::maintain(*db, policy, maintenanceCancelled_);
    }));
    maintenance_->start(QThread::LowPriority);
}

// ---- The stream and the poll. 08 §2–§4. ------------------------------------

void SessionController::connectSync()
{
    connect(&scheduler_, &SyncScheduler::due, this, [this] {
        if (state_ != State::Connected) {
            return;
        }
        // The ranked feed comes in a new order every time; it is not pulled
        // from under somebody reading it.
        if (!rankedSource() || readingAtTop_) {
            fetch(true);
        }
        refreshNotifications();
        // What a busy server turned away is offered again.
        if (!offline_ && composer_ != nullptr) {
            composer_->sendOutbox();
        }
    });
    connect(&scheduler_, &SyncScheduler::resumed, this, &SessionController::resumeSync);
    connect(settings_, &SettingsController::syncChanged, this, [this] {
        scheduler_.setInterval(settings_->pollIntervalSeconds());
        Q_EMIT syncChanged();
    });

    connect(streaming_, &network::StreamingClient::stateChanged, this, [this] {
        const bool now = streaming_->connected();
        if (now != wasStreaming_) {
            wasStreaming_ = now;
            // A connection that comes (back) is a gap, not a resume: what was
            // posted meanwhile was not streamed. The page asked for now joins
            // the two; until it is in, a streamed post gets a gap under it.
            homeContinuous_ = false;
            ++streamEpoch_;
            scheduler_.setStreaming(now);
            if (now && state_ == State::Connected) {
                if (fetching_) {
                    headQueued_ = true;
                } else {
                    fetch(true);
                }
                refreshNotifications();
            }
        }
        Q_EMIT syncChanged();
    });
    connect(streaming_, &network::StreamingClient::statusReceived, this,
            [this](const QString&, const QByteArray& payload) { adoptStreamedStatus(payload); });
    connect(streaming_, &network::StreamingClient::statusUpdated, this,
            [this](const QString&, const QByteArray& payload) {
                if (const auto status = models::Status::fromJson(
                        QJsonDocument::fromJson(payload).object())) {
                    adoptFreshStatus(*status);
                }
            });
    connect(streaming_, &network::StreamingClient::statusDeleted, this,
            [this](const QString&, const QString& id) { removeEverywhere(id); });
    // A lively thread brings several in a second; the list is read once.
    notificationsSoon_.setSingleShot(true);
    notificationsSoon_.setInterval(500);
    connect(&notificationsSoon_, &QTimer::timeout, this,
            &SessionController::refreshNotifications);
    connect(streaming_, &network::StreamingClient::notificationReceived, this,
            [this](const QByteArray&) {
                if (!notificationsSoon_.isActive()) {
                    notificationsSoon_.start();
                }
            });
    connect(streaming_, &network::StreamingClient::unhandledEvent, this,
            [this](const QString& event) {
                if (event == QLatin1String("filters_changed")) {
                    filters_.refresh();
                } else if (event == QLatin1String("notifications_merged")) {
                    refreshNotifications();
                } else if (event.startsWith(QLatin1String("announcement"))) {
                    announcements_.refresh();
                }
            });
}

void SessionController::adoptStreamedStatus(const QByteArray& payload)
{
    // A status arriving over the socket goes into the store as a polled one
    // does, so there is one set of gap rules.
    const auto status = models::Status::fromJson(QJsonDocument::fromJson(payload).object());
    if (!status || !repo_) {
        return;
    }
    // The user stream is the home timeline's, whatever My Feed shows now; it
    // is shown only while My Feed shows home.
    const QString home = QStringLiteral("home");
    const bool wasEmpty = repo_->newestId(accountId_, home).isEmpty();
    const auto merged = repo_->mergeStreamed(accountId_, home, *status, homeContinuous_);
    // The next one follows on this one, whatever is missing below it.
    homeContinuous_ = true;
    if (source_ == home) {
        adoptNewPosts(merged.insertedIds, wasEmpty);
        loadFromCache(QSet<QString>{status->id, status->displayed().id});
    }
}

void SessionController::removeEverywhere(const QString& statusId)
{
    if (statusId.isEmpty()) {
        return;
    }
    const bool wasOpen = thread_ != nullptr && thread_->focusedStatusId() == statusId;
    for (TimelineModel* m : timelineModels()) {
        m->removeStatus(statusId);
    }
    if (repo_) {
        repo_->removeStatus(accountId_, statusId);
    }
    if (held_.removeAll(statusId) > 0) {
        Q_EMIT newPostsChanged();
    }
    // The open thread about it has nothing left to show.
    if (wasOpen) {
        closeThread();
    }
}

void SessionController::resumeSync()
{
    if (state_ != State::Connected || expired_) {
        return;
    }
    // Requests from before are answered never, or by a timeout much later:
    // whoever waits for them stops waiting.
    ++fetchGeneration_;
    fetching_ = false;
    headQueued_ = false;
    olderFailed_.invalidate();
    fillingGap_.clear();
    notificationsLoading_ = false;
    ++notificationsListGeneration_;
    homeContinuous_ = false;
    conversations_.giveUp();
    Q_EMIT timelineStateChanged();
    Q_EMIT notificationsStateChanged();
    streaming_->restart();
    fetch(true);
    refreshNotifications();
    for (FeedController* feed : std::as_const(feeds_)) {
        feed->resume();
    }
}

// ---- Notifications. G68. ----------------------------------------------------

namespace {

constexpr int kNotificationPage = 40;
/// How far down a refresh reads to meet what is already in the list.
constexpr int kNotificationPagesAtMost = 5;

QString oldestIdOf(const QList<models::Notification>& page)
{
    QString oldest;
    for (const models::Notification& n : page) {
        if (oldest.isEmpty() || models::isNewerId(oldest, n.oldestId)) {
            oldest = n.oldestId;
        }
    }
    return oldest;
}

}  // namespace

void SessionController::refreshNotifications()
{
    // G70 — the Direct messages badge keeps up with the same poll.
    if (signedIn()) {
        conversations_.refresh();
    }
    if (notifications_ == nullptr || !signedIn()) {
        return;
    }
    // A newer request — another filter — makes an older one void.
    readNotificationPages(capabilities_.groupedNotifications, notifications_->filter(),
                          ++notificationsGeneration_, {}, 0);
    refreshUnreadCount();
}

void SessionController::readNotificationPages(bool grouped, const QString& filter,
                                              int generation,
                                              QList<models::Notification> collected, int pages)
{
    // 05 §7 — prefer v2 grouped; fall back to v1 where the capability is
    // absent. The two payloads are genuinely different shapes.
    const QStringList types = NotificationModel::typesFor(filter);
    network::Endpoint endpoint = grouped
        ? network::Endpoint::notifications::listV2(types, {})
        : network::Endpoint::notifications::listV1(types, {});
    endpoint.paged(kNotificationPage, oldestIdOf(collected));

    client_->send(endpoint).then(this, forThisAccount(
        [this, grouped, generation, filter, collected = std::move(collected), pages](
            const network::Result<network::Response>& r) mutable {
        if (generation != notificationsGeneration_) {
            return;
        }
        if (!r) {
            if (grouped && r.error().httpStatus == 404) {
                // The capability probe said v2 and the server disagrees.
                capabilities_.groupedNotifications = false;
                refreshNotifications();
                return;
            }
            setNotificationsError(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                    : r.error().serverMessage);
            return;
        }
        setNotificationsError({});
        const QList<models::Notification> page = decodeNotifications(*r);
        QSet<QString> known;
        for (const models::Notification& n : std::as_const(collected)) {
            known.insert(n.id);
        }
        const qsizetype before = collected.size();
        for (const models::Notification& n : page) {
            if (!known.contains(n.id)) {
                collected.append(n);
            }
        }
        const bool more = page.size() >= kNotificationPage || r->link.next.has_value();
        const QString held = notifications_->newestId();
        const bool sameList = notificationsFilterLoaded_ == filter && !held.isEmpty();
        // Down to a notification the list already has, nothing is missing.
        const bool meets = !models::isNewerId(oldestIdOf(collected), held);
        if (sameList && !meets && more && collected.size() > before
            && pages + 1 < kNotificationPagesAtMost) {
            readNotificationPages(grouped, filter, generation, std::move(collected), pages + 1);
            return;
        }
        adoptNotifications(collected, more, sameList && (meets || !more), filter);
    }));
}

void SessionController::adoptNotifications(const QList<models::Notification>& page, bool more,
                                           bool meets, const QString& filter)
{
    // G68 — a poll over the same filter adds what is new at the top and keeps
    // older pages already loaded. Another filter starts over, and so does a
    // list that is too far behind: joined, it would hide what lies between.
    if (meets) {
        notifications_->mergeNewest(page);
    } else {
        ++notificationsListGeneration_;
        notificationsLoading_ = false;
        notifications_->setNotifications(page);
        notificationsFilterLoaded_ = filter;
        notificationsExhausted_ = !more;
        Q_EMIT notificationsStateChanged();
    }
    // G65 — told before reading it on screen moves the marker, so what is
    // decided about desktop notifications sees the marker as it was.
    Q_EMIT notificationsFetched(page);
    // G64 — a request that arrived since the list was read.
    for (const models::Notification& n : page) {
        if (n.kind == models::NotificationKind::FollowRequest
            && models::isNewerId(n.newestId, newestRequestNote_)) {
            const bool known = !newestRequestNote_.isEmpty();
            newestRequestNote_ = n.newestId;
            if (known) {
                refreshFollowRequests();
            }
            break;
        }
    }
    if (notificationsVisible_) {
        advanceNotificationsMarker();
    }
    if (!unreadCountAvailable_) {
        refreshUnreadCount();
    }
}

void SessionController::loadOlderNotifications()
{
    if (notifications_ == nullptr || !signedIn() || notificationsLoading_
        || notificationsExhausted_) {
        return;
    }
    const QString maxId = notifications_->oldestId();
    if (maxId.isEmpty()) {
        return;
    }
    const QString filter = notifications_->filter();
    const QStringList types = NotificationModel::typesFor(filter);
    network::Endpoint endpoint = capabilities_.groupedNotifications
        ? network::Endpoint::notifications::listV2(types, {})
        : network::Endpoint::notifications::listV1(types, {});
    endpoint.paged(kNotificationPage, maxId);
    notificationsLoading_ = true;
    Q_EMIT notificationsStateChanged();
    // Only a list started over makes the page void. A poll meanwhile adds at
    // the top and leaves the bottom, where this one goes, as it is.
    const int generation = notificationsListGeneration_;
    client_->send(endpoint).then(this, forThisAccount([this, generation, filter](
                                          const network::Result<network::Response>& r) {
        if (generation != notificationsListGeneration_) {
            return;   // the flag is the newer request's, or was cleared
        }
        notificationsLoading_ = false;
        if (r && filter == notifications_->filter()) {
            const QList<models::Notification> page = decodeNotifications(*r);
            notifications_->appendNotifications(page);
            notificationsExhausted_ = page.isEmpty()
                || (page.size() < kNotificationPage && !r->link.next);
        }
        Q_EMIT notificationsStateChanged();
    }));
}

}  // namespace aloha::ui
