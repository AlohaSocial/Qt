// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/DesktopController.h"
#include "aloha/platform/GlobalShortcut.h"

#include "aloha/platform/AutostartService.h"
#include "aloha/platform/BadgeService.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/platform/TrayService.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/DesktopNotifier.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/NotificationResponder.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SettingsController.h"

#include <QCursor>
#include <QGuiApplication>
#include <QLocale>
#include <QPointer>
#include <QScreen>
#include <QSettings>

#include <algorithm>

namespace aloha::ui {

namespace {
const QString kTrayShown = QStringLiteral("desktop/trayShown");
const QString kCloseToTray = QStringLiteral("desktop/closeToTray");
const QString kToldAboutTray = QStringLiteral("desktop/toldAboutTray");
const QString kPausedUntil = QStringLiteral("notifications/pausedUntil");
}  // namespace

DesktopController::DesktopController(SessionController* session,
                                     NotificationModel* notifications, Services services,
                                     QObject* parent)
    : QObject(parent), session_(session), notes_(notifications), services_(services)
{
    appActive_ = [] {
        return qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr
            && QGuiApplication::applicationState() == Qt::ApplicationActive;
    };
    clock_ = [] { return QDateTime::currentDateTimeUtc(); };

    QSettings settings;
    trayShown_ = settings.value(kTrayShown, platform::TrayService::shownByDefault()).toBool();
    closeToTray_ = settings.value(kCloseToTray, true).toBool();
    pausedUntil_ = settings.value(kPausedUntil).toDateTime();
    globalShortcut_ = settings.value(QStringLiteral("desktop/globalShortcut"), false).toBool();
    focusMode_ = settings.value(QStringLiteral("focus/on"), false).toBool();
    if (focusMode_ && session_ != nullptr) {
        session_->settings()->setFocus(true);
    }
    if (services_.shortcut != nullptr) {
        connect(services_.shortcut, &platform::GlobalShortcut::activated, this, [this] {
            if (globalShortcut_) {
                Q_EMIT composeRequested();
            }
        });
        // Linux: the desktop asks the person and answers later.
        connect(services_.shortcut, &platform::GlobalShortcut::resolved, this, [this](bool granted) {
            shortcutRefused_ = globalShortcut_ && !granted;
            Q_EMIT changed();
        });
        if (globalShortcut_) {
            shortcutRefused_ = !services_.shortcut->setEnabled(true);
        }
    }

    pauseTimer_.setSingleShot(true);
    connect(&pauseTimer_, &QTimer::timeout, this, [this] {
        // The pause is over: what waited and is still unread is raised now.
        rebuildMenus();
        Q_EMIT changed();
        evaluate(lastPage_);
    });
    schedulePauseEnd();

    deliveryTimer_.setSingleShot(true);
    connect(&deliveryTimer_, &QTimer::timeout, this, [this] { evaluate(lastPage_); });
    connect(session_->settings(), &SettingsController::notificationsChanged, this,
            &DesktopController::deliveryChanged);

    connect(session_, &SessionController::notificationsFetched, this,
            &DesktopController::evaluate);
    connect(session_, &SessionController::notificationsMarkerLoaded, this,
            [this] { evaluate(lastPage_); });
    connect(session_, &SessionController::stateChanged, this, [this] {
        accountChanged();
        updateBadge();
        rebuildMenus();
    });
    connect(notes_, &NotificationModel::unreadChanged, this, [this] {
        updateBadge();
        rebuildMenus();
    });

    if (services_.notifications != nullptr) {
        connect(services_.notifications, &platform::NotificationService::activated, this,
                &DesktopController::activate);
        connect(services_.notifications, &platform::NotificationService::availabilityChanged,
                this, &DesktopController::changed);
        wireActions();
    }
    if (services_.tray != nullptr) {
        connect(services_.tray, &platform::TrayService::popoverRequested, this,
                &DesktopController::popoverRequested);
        connect(services_.tray, &platform::TrayService::menuTriggered, this,
                &DesktopController::onTrayMenu);
        services_.tray->setVisible(trayShown_);
    }
    if (services_.badge != nullptr) {
        connect(services_.badge, &platform::BadgeService::menuTriggered, this,
                &DesktopController::onTrayMenu);
        services_.badge->setMenu({{QStringLiteral("newPost"), tr("New Post")},
                                  {QStringLiteral("activities"), tr("Activities")}});
    }
    if (services_.autostart != nullptr) {
        services_.autostart->setAnswerHandler([self = QPointer(this)](const QString& error) {
            if (self != nullptr) {
                self->startAtLoginError_ = error.isEmpty() ? QString()
                                                           : tr("That did not work: %1").arg(error);
                Q_EMIT self->changed();
            }
        });
    }
    if (closingKeepsRunning()
        && qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        // macOS forwards a click on the Dock icon as an activation even when
        // the app is already active; with no window shown, that is the
        // person asking for it back.
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive) {
                        Q_EMIT reopenRequested();
                    }
                });
    }
    accountChanged();
    updateBadge();
    rebuildMenus();
}

DesktopController::~DesktopController() = default;

void DesktopController::setAppActiveProvider(std::function<bool()> provider)
{
    appActive_ = std::move(provider);
}

void DesktopController::setClock(std::function<QDateTime()> clock)
{
    clock_ = std::move(clock);
    schedulePauseEnd();
}

// ---- G65: deciding and raising. -------------------------------------------

void DesktopController::accountChanged()
{
    const QString key = session_->accountKey();
    if (key == accountKey_) {
        return;
    }
    accountKey_ = key;
    lastPage_.clear();
    waiting_.clear();
    deliveryTimer_.stop();
    raised_.clear();
    loadDelivery();
    if (!key.isEmpty() && session_->repository() != nullptr) {
        raised_ = session_->repository()->raisedNotifications(key);
    }
}

void DesktopController::evaluate(const QList<models::Notification>& page)
{
    accountChanged();
    if (accountKey_.isEmpty() || session_->sessionExpired() || page.isEmpty()) {
        return;
    }
    lastPage_ = page;
    const SettingsController* settings = session_->settings();
    const QDateTime now = clock_();
    const bool active = appActive_ && appActive_();

    NotifierInput in;
    in.page = page;
    // What waits may have left the first page by now.
    for (const models::Notification& n : std::as_const(waiting_)) {
        if (std::none_of(page.cbegin(), page.cend(),
                         [&n](const models::Notification& other) { return other.id == n.id; })) {
            in.page.append(n);
        }
    }
    in.delivery = deliveryPlan();
    in.readMarker = session_->notificationsMarker();
    in.markerKnown = session_->notificationsMarkerKnown();
    in.raised = raised_;
    in.accountAddedAt = session_->accountAddedAt();
    in.now = now;
    in.enabled = settings->desktopNotifications();
    in.kinds = settings->enabledNotificationKinds();
    in.filters = session_->filters()->list();
    in.showCounts = settings->showCounts();
    in.quiet = settings->quietHours()
            && DesktopNotifier::inQuietHours(settings->quietFrom(), settings->quietTo(),
                                             now.toLocalTime().time());
    in.paused = paused();
    in.activitiesOnScreen = active && session_->notificationsVisible();
    in.threadOnScreen = active ? session_->openThreadId() : QString();

    const NotifierDecision decision = DesktopNotifier::decide(in);
    noteDelivered(decision, now);
    if (!decision.settled.isEmpty()) {
        QList<store::TimelineRepository::RaisedNotification> rows;
        for (const models::Notification& n : decision.settled) {
            raised_.insert(n.id, n.groupCount);
            rows.append({n.id, n.kindRaw, n.createdAt.value_or(QDateTime()), n.groupCount});
        }
        if (session_->repository() != nullptr) {
            session_->repository()->markNotificationsRaised(accountKey_, rows);
        }
    }
    if (services_.notifications != nullptr) {
        for (const platform::DesktopNotification& n : decision.post) {
            postFor(accountKey_, n);
        }
    }
}

// ---- The digest and the hourly bundle. 08 §8. ------------------------------

DeliveryPlan DesktopController::deliveryPlan() const
{
    DeliveryPlan plan = delivery_;
    const SettingsController* settings = session_->settings();
    plan.digest = settings->notificationDigest();
    plan.digestHours = settings->digestHours();
    plan.hourly = settings->hourlyBundles();
    return plan;
}

void DesktopController::loadDelivery()
{
    delivery_ = {};
    if (accountKey_.isEmpty()) {
        return;
    }
    const QSettings settings;
    const QString scope = QStringLiteral("accounts/%1/").arg(accountKey_);
    delivery_.lastDigest = settings.value(scope + QStringLiteral("lastDigestAt")).toDateTime();
    delivery_.lastBundle = settings.value(scope + QStringLiteral("lastBundleAt")).toDateTime();
    delivery_.digest = session_->settings()->notificationDigest();
    delivery_.digestHours = session_->settings()->digestHours();
}

void DesktopController::deliveryChanged()
{
    const SettingsController* settings = session_->settings();
    if (accountKey_.isEmpty() || accountKey_ != session_->accountKey()
        || (delivery_.digest == settings->notificationDigest()
            && delivery_.digestHours == settings->digestHours())) {
        return;
    }
    // New hours count from now on: choosing 14:00 at three in the afternoon
    // means tomorrow.
    delivery_.digest = settings->notificationDigest();
    delivery_.digestHours = settings->digestHours();
    delivery_.lastDigest = clock_();
    QSettings().setValue(QStringLiteral("accounts/%1/lastDigestAt").arg(accountKey_),
                         delivery_.lastDigest);
    evaluate(lastPage_);
}

void DesktopController::noteDelivered(const NotifierDecision& decision, const QDateTime& now)
{
    waiting_ = decision.waiting;
    const QString scope = QStringLiteral("accounts/%1/").arg(accountKey_);
    if (decision.digestDelivered
        || (session_->settings()->notificationDigest() && !delivery_.lastDigest.isValid())) {
        delivery_.lastDigest = now;
        QSettings().setValue(scope + QStringLiteral("lastDigestAt"), now);
    }
    if (decision.bundleDelivered) {
        delivery_.lastBundle = now;
        QSettings().setValue(scope + QStringLiteral("lastBundleAt"), now);
    }
    deliveryTimer_.stop();
    if (decision.nextDue.isValid()) {
        deliveryTimer_.start(static_cast<int>(
            std::clamp<qint64>(now.msecsTo(decision.nextDue) + 500, 500, 24 * 3600 * 1000)));
    }
}

void DesktopController::postFor(const QString& accountId, platform::DesktopNotification n)
{
    // The buttons act as the account it came for, whoever is shown by then.
    NotificationSubject subject = NotificationSubject::fromPayload(n.payload);
    n.target = DesktopNotifier::forAccount(accountId, n.target);
    subject.accountId = accountId;
    subject.target = n.target;
    n.payload = subject.toPayload();
    services_.notifications->post(n);
}

void DesktopController::wireActions()
{
    responder_ = new NotificationResponder(session_->accountRepository(),
                                           session_->draftRepository(),
                                           session_->networkAccessManager(), this);
    services_.notifications->prepare(NotificationResponder::actionSets());
    connect(services_.notifications, &platform::NotificationService::actionTriggered, this,
            [this](const QString& id, const QString& payload, const QString& text) {
                const NotificationSubject subject = NotificationSubject::fromPayload(payload);
                // An old notification must not move the marker back to it.
                if (id == QLatin1String(NotificationResponder::kRead)
                    && session_->readNotificationsUpTo(subject.accountId, subject.newestId)) {
                    return;
                }
                responder_->respond(id, subject, text);
            });
    connect(responder_, &NotificationResponder::openRequested, this,
            &DesktopController::activate);
    connect(responder_, &NotificationResponder::statusChanged, session_,
            &SessionController::adoptStatusOf);
    connect(responder_, &NotificationResponder::replied, session_,
            &SessionController::noteReplySent);
    connect(responder_, &NotificationResponder::markedRead, session_,
            &SessionController::noteNotificationsRead);
    connect(responder_, &NotificationResponder::failed, this,
            [this](const NotificationSubject& subject, const QString& title,
                   const QString& body) {
                platform::DesktopNotification n;
                n.key = QStringLiteral("unsent-") + subject.statusId;
                n.title = title;
                n.body = body;
                n.threadId = n.key;
                n.target = subject.target;
                n.urgent = true;
                services_.notifications->post(n);
            });
}

void DesktopController::activate(const QString& address)
{
    Q_EMIT showWindowRequested();
    const auto [account, target] = DesktopNotifier::accountAndTarget(address);
    if (!account.isEmpty() && account != session_->accountKey()) {
        session_->switchAccount(account);
        if (session_->accountKey() != account) {
            return;   // signed out since: nobody else may answer for it
        }
    }
    if (target.startsWith(QLatin1String("status:"))) {
        session_->openThread(target.mid(7));
    } else if (target.startsWith(QLatin1String("profile:"))) {
        session_->openProfile(target.mid(8));
    } else if (target == QLatin1String("year") || target == QLatin1String("report")) {
        Q_EMIT eventRequested(target);
    } else if (target == QLatin1String("activities")) {
        Q_EMIT activitiesRequested();
    }
}

bool DesktopController::notificationsAvailable() const
{
    return services_.notifications != nullptr && services_.notifications->available();
}

QString DesktopController::notificationsUnavailableReason() const
{
    if (services_.notifications == nullptr) {
        return tr("Notifications are not available on this system.");
    }
    return services_.notifications->unavailableReason();
}

bool DesktopController::paused() const
{
    return focusMode_ || (pausedUntil_.isValid() && pausedUntil_ > clock_());
}

void DesktopController::setFocusMode(bool on)
{
    if (on == focusMode_) {
        return;
    }
    focusMode_ = on;
    QSettings settings;
    settings.setValue(QStringLiteral("focus/on"), on);
    // Laid over the person's choices, never written into them: "Show the
    // numbers" is kept on their server and followed by their other apps.
    if (session_ != nullptr) {
        session_->settings()->setFocus(on);
    }
    rebuildMenus();
    Q_EMIT changed();
    // Focus is over: what waited and is still unread is raised now, as when
    // a pause ends.
    if (!on && !paused()) {
        evaluate(lastPage_);
    }
}

QString DesktopController::pausedText() const
{
    if (!paused()) {
        return {};
    }
    if (focusMode_ && !(pausedUntil_.isValid() && pausedUntil_ > clock_())) {
        return tr("Notifications wait while Focus is on");
    }
    return tr("Notifications resume at %1")
        .arg(QLocale().toString(pausedUntil_.toLocalTime().time(),
                                        QLocale::ShortFormat));
}

void DesktopController::pauseForAnHour()
{
    pausedUntil_ = clock_().addSecs(3600);
    QSettings().setValue(kPausedUntil, pausedUntil_);
    schedulePauseEnd();
    rebuildMenus();
    Q_EMIT changed();
}

void DesktopController::resumeNotifications()
{
    pausedUntil_ = {};
    QSettings().remove(kPausedUntil);
    pauseTimer_.stop();
    rebuildMenus();
    Q_EMIT changed();
    evaluate(lastPage_);
}

void DesktopController::schedulePauseEnd()
{
    pauseTimer_.stop();
    // The timed pause only: Focus has no end of its own to wait for.
    if (pausedUntil_.isValid() && pausedUntil_ > clock_()) {
        pauseTimer_.start(static_cast<int>(
            std::clamp<qint64>(clock_().msecsTo(pausedUntil_) + 500, 0, 3600 * 1000 + 1000)));
    }
}

// ---- G66: the tray. -------------------------------------------------------

bool DesktopController::trayAvailable() const
{
    return services_.tray != nullptr && services_.tray->available();
}

QString DesktopController::trayStyle() const
{
    return platform::TrayService::style();
}

void DesktopController::setTrayShown(bool shown)
{
    if (trayShown_ == shown) {
        return;
    }
    trayShown_ = shown;
    QSettings().setValue(kTrayShown, shown);
    if (services_.tray != nullptr) {
        services_.tray->setVisible(shown);
    }
    Q_EMIT changed();
}

bool DesktopController::closingKeepsRunning() const
{
    return platform::TrayService::closingLastWindowKeepsRunning();
}

bool DesktopController::globalShortcutAvailable() const
{
    return services_.shortcut != nullptr && services_.shortcut->available();
}

QString DesktopController::globalShortcutKey() const
{
    return services_.shortcut != nullptr ? services_.shortcut->keyText() : QString();
}

void DesktopController::setGlobalShortcut(bool on)
{
    if (on == globalShortcut_) {
        return;
    }
    globalShortcut_ = on;
    QSettings().setValue(QStringLiteral("desktop/globalShortcut"), on);
    shortcutRefused_ = services_.shortcut != nullptr && !services_.shortcut->setEnabled(on);
    Q_EMIT changed();
}

void DesktopController::setCloseToTray(bool on)
{
    if (closeToTray_ == on) {
        return;
    }
    closeToTray_ = on;
    QSettings().setValue(kCloseToTray, on);
    Q_EMIT changed();
}

bool DesktopController::keepRunningOnClose()
{
    if (closingKeepsRunning()) {
        return true;
    }
    if (!closeToTray_ || !trayShown_ || !trayAvailable()) {
        return false;
    }
    QSettings settings;
    if (!settings.value(kToldAboutTray, false).toBool()) {
        // 09 §4 — once, and never again.
        settings.setValue(kToldAboutTray, true);
        services_.tray->showMessage(
            tr("Aloha Social is still running"),
            tr("It keeps checking for activities. Quit it from its icon in the "
               "system tray."));
    }
    return true;
}

bool DesktopController::startHidden(bool backgroundArgument) const
{
    return backgroundArgument && !closingKeepsRunning() && trayShown_ && trayAvailable();
}

DesktopController::PopoverPlacement DesktopController::popoverPlacement(
    const QList<QRect>& screens, const QList<QRect>& workAreas, int primary,
    const QRect& icon, const QPoint& cursor, bool cursorFirst, bool topTray,
    const QSize& preferred)
{
    const auto screenAt = [&screens](const QPoint& point) {
        for (int i = 0; i < screens.size(); ++i) {
            if (screens.at(i).contains(point)) {
                return i;
            }
        }
        return -1;
    };
    const int iconScreen = icon.isValid() ? screenAt(icon.center()) : -1;
    const int cursorScreen = screenAt(cursor);
    // Explorer can report an icon rectangle on the wrong screen (or no
    // rectangle at all, for example in the overflow flyout). A Windows
    // tray trigger has the cursor in the screen that received the click.
    const int selected = cursorFirst && cursorScreen >= 0 ? cursorScreen
        : iconScreen >= 0 ? iconScreen
        : cursorScreen >= 0 ? cursorScreen : primary;
    const QRect area = selected >= 0 && selected < workAreas.size()
            && workAreas.at(selected).isValid()
        ? workAreas.at(selected) : QRect(0, 0, 1280, 800);
    constexpr int gap = 6;
    const int marginX = std::min(gap, (area.width() - 1) / 2);
    const int marginY = std::min(gap, (area.height() - 1) / 2);
    const int width = std::clamp(preferred.width(), 1, area.width() - 2 * marginX);
    const int height = std::clamp(preferred.height(), 1, area.height() - 2 * marginY);

    QRect anchor;
    if (icon.isValid() && iconScreen == selected
            && (!cursorFirst || cursorScreen < 0 || icon.adjusted(-gap, -gap, gap, gap).contains(cursor))) {
        anchor = icon;
    } else if (cursorScreen >= 0 && cursorScreen == selected) {
        anchor = QRect(cursor, QSize(1, 1));
    }

    QPoint at(area.right() + 1 - width - marginX,
              topTray ? area.top() + marginY : area.bottom() + 1 - height - marginY);
    if (anchor.isValid()) {
        const QPoint centre = anchor.center();
        if (centre.x() < area.left()) {
            at = QPoint(anchor.right() + 1 + gap, centre.y() - height / 2);
        } else if (centre.x() > area.right()) {
            at = QPoint(anchor.left() - width - gap, centre.y() - height / 2);
        } else {
            // Top and bottom bars (including an overflow flyout within the
            // available area) open toward the centre of the selected screen.
            at = QPoint(centre.x() - width / 2,
                        centre.y() < area.center().y() ? anchor.bottom() + 1 + gap
                                                      : anchor.top() - height - gap);
        }
    }
    at.setX(std::clamp(at.x(), area.left() + marginX, area.right() + 1 - width - marginX));
    at.setY(std::clamp(at.y(), area.top() + marginY, area.bottom() + 1 - height - marginY));
    return {selected, QRect(at, QSize(width, height))};
}

QRect DesktopController::preparePopover(QWindow* window, int width, int height) const
{
    const QRect icon = services_.tray != nullptr ? services_.tray->geometry() : QRect();
    QList<QScreen*> displays;
    QList<QRect> screens;
    QList<QRect> workAreas;
    QPoint cursor;
    int primary = -1;
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        displays = QGuiApplication::screens();
        primary = static_cast<int>(displays.indexOf(QGuiApplication::primaryScreen()));
        cursor = QCursor::pos();
        for (const QScreen* display : displays) {
            screens.append(display->geometry());
            workAreas.append(display->availableGeometry());
        }
    }
#if defined(Q_OS_WIN)
    constexpr bool cursorFirst = true;
#else
    constexpr bool cursorFirst = false;
#endif
    const auto placement = popoverPlacement(screens, workAreas, primary, icon, cursor,
                                            cursorFirst, closingKeepsRunning(), QSize(width, height));
    // Set the native window's target screen first, so Qt picks that screen's
    // scaling when it converts the subsequent logical geometry to native pixels.
    if (window != nullptr) {
        if (placement.screenIndex >= 0 && placement.screenIndex < displays.size()) {
            window->setScreen(displays.at(placement.screenIndex));
        }
        window->setGeometry(placement.geometry);
    }
    return placement.geometry;
}

void DesktopController::onTrayMenu(const QString& id)
{
    if (id == QLatin1String("newPost")) {
        if (session_->signedIn()) {
            Q_EMIT showWindowRequested();
            Q_EMIT composeRequested();
        }
    } else if (id == QLatin1String("open")) {
        Q_EMIT showWindowRequested();
    } else if (id == QLatin1String("activities")) {
        activate(QStringLiteral("activities"));
    } else if (id == QLatin1String("pause")) {
        pauseForAnHour();
    } else if (id == QLatin1String("resume")) {
        resumeNotifications();
    } else if (id == QLatin1String("quit")) {
        Q_EMIT quitRequested();
    }
}

void DesktopController::rebuildMenus()
{
    if (services_.tray == nullptr) {
        return;
    }
    // 09 §4 — New Post, Open, the unread count, a pause, Quit.
    QList<platform::TrayService::MenuItem> items;
    items.append({QStringLiteral("newPost"), tr("New Post"), session_->signedIn(), false});
    items.append({QStringLiteral("open"), tr("Open Aloha Social"), true, false});
    if (badgeCount_ > 0) {
        items.append({QStringLiteral("activities"),
                      tr("%n unread activities", nullptr, badgeCount_), true, true});
    }
    if (paused()) {
        items.append({QStringLiteral("resume"), tr("Resume Notifications"), true, true});
    } else {
        items.append({QStringLiteral("pause"), tr("Pause Notifications for an Hour"),
                      session_->signedIn(), true});
    }
    items.append({QStringLiteral("quit"), tr("Quit Aloha Social"), true, true});
    services_.tray->setMenu(items);
    services_.tray->setToolTip(badgeCount_ > 0
                                   ? tr("Aloha Social, %n unread", nullptr, badgeCount_)
                                   : tr("Aloha Social"));
}

// ---- G114: the badge. -----------------------------------------------------

void DesktopController::updateBadge()
{
    const int count = session_->signedIn() && !session_->sessionExpired()
        ? std::max(0, notes_->unread()) : 0;
    if (services_.badge != nullptr) {
        services_.badge->setCount(count);
    }
    if (services_.tray != nullptr) {
        services_.tray->setUnread(count);
    }
    if (count != badgeCount_) {
        badgeCount_ = count;
        Q_EMIT changed();
    }
}

// ---- G116: open at login. -------------------------------------------------

bool DesktopController::startAtLoginAvailable() const
{
    return services_.autostart != nullptr && services_.autostart->available();
}

QString DesktopController::startAtLoginReason() const
{
    if (services_.autostart == nullptr) {
        return tr("Opening at login is not available on this system.");
    }
    return services_.autostart->unavailableReason();
}

bool DesktopController::startAtLogin() const
{
    return startAtLoginAvailable()
        && services_.autostart->state() != platform::AutostartService::State::Off;
}

bool DesktopController::startAtLoginNeedsApproval() const
{
    return startAtLoginAvailable()
        && services_.autostart->state() == platform::AutostartService::State::NeedsApproval;
}

void DesktopController::setStartAtLogin(bool on)
{
    if (!startAtLoginAvailable() || startAtLogin() == on) {
        return;
    }
    QString error;
    startAtLoginError_ = services_.autostart->setEnabled(on, &error)
        ? QString()
        : tr("That did not work: %1").arg(error);
    Q_EMIT changed();
}

void DesktopController::openLoginItems()
{
    if (services_.autostart != nullptr) {
        services_.autostart->openSystemSettings();
    }
}

}  // namespace aloha::ui
