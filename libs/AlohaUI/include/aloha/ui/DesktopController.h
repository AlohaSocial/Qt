// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Batch 4 — the desktop presence, as QML sees it (`desktop`):
//
//  - G65 desktop notifications: every first page of notifications the
//    session reads goes through DesktopNotifier; what it raises goes to the
//    platform's NotificationService, and a click comes back here and opens
//    the post, the person, or Activities.
//  - G66 the tray (menu bar extra on macOS) with its popover and menu, and
//    "Close to tray" on Windows and Linux.
//  - G114 the unread count on the Dock or taskbar icon, and the Dock menu.
//  - G116 Open at login.
//
// The platform services are interfaces (01 §7) handed in by main.cpp; the
// tests hand in fakes, so nothing here ever reaches the person's system.

#include "aloha/models/Notification.h"
#include "aloha/ui/NotificationDelivery.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTimer>
#include <QWindow>

#include <functional>

namespace aloha::platform {
class GlobalShortcut;
class AutostartService;
class BadgeService;
class NotificationService;
class TrayService;
struct DesktopNotification;
}  // namespace aloha::platform

namespace aloha::ui {

class NotificationModel;
struct NotifierDecision;
class NotificationResponder;
class SessionController;

class DesktopController : public QObject {
    Q_OBJECT

    // G65
    Q_PROPERTY(bool notificationsAvailable READ notificationsAvailable NOTIFY changed)
    Q_PROPERTY(QString notificationsUnavailableReason READ notificationsUnavailableReason
                   NOTIFY changed)
    /// "Pause notifications for an hour", from the tray menu and Settings.
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    /// "Notifications resume at 15:40".
    Q_PROPERTY(QString pausedText READ pausedText NOTIFY changed)

    // G66
    Q_PROPERTY(bool trayAvailable READ trayAvailable CONSTANT)
    /// "menuBar" on macOS, "tray" elsewhere.
    Q_PROPERTY(QString trayStyle READ trayStyle CONSTANT)
    Q_PROPERTY(bool trayShown READ trayShown WRITE setTrayShown NOTIFY changed)
    /// macOS: closing the window leaves the app running, as on every Mac.
    Q_PROPERTY(bool closingKeepsRunning READ closingKeepsRunning CONSTANT)
    /// Windows and Linux: closing the window hides it to the tray.
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY changed)

    // G116
    Q_PROPERTY(bool startAtLoginAvailable READ startAtLoginAvailable CONSTANT)
    Q_PROPERTY(QString startAtLoginReason READ startAtLoginReason CONSTANT)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY changed)
    /// macOS: waiting for the person to allow it in Login Items.
    Q_PROPERTY(bool startAtLoginNeedsApproval READ startAtLoginNeedsApproval NOTIFY changed)
    Q_PROPERTY(QString startAtLoginError READ startAtLoginError NOTIFY changed)

    // G114
    /// What the badge shows: the unread count while signed in, else 0.
    Q_PROPERTY(int badgeCount READ badgeCount NOTIFY changed)
    /// G115 — New Post from anywhere.
    Q_PROPERTY(bool globalShortcutAvailable READ globalShortcutAvailable CONSTANT)
    Q_PROPERTY(QString globalShortcutKey READ globalShortcutKey NOTIFY changed)
    Q_PROPERTY(bool globalShortcut READ globalShortcut WRITE setGlobalShortcut NOTIFY changed)
    Q_PROPERTY(bool globalShortcutRefused READ globalShortcutRefused NOTIFY changed)
    /// G91 — Focus: no numbers, no boosts, no trends, notifications held
    /// until it is switched off.
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY changed)

public:
    struct Services {
        platform::NotificationService* notifications = nullptr;
        platform::TrayService* tray = nullptr;
        platform::BadgeService* badge = nullptr;
        platform::AutostartService* autostart = nullptr;
        platform::GlobalShortcut* shortcut = nullptr;
    };

    DesktopController(SessionController* session, NotificationModel* notifications,
                      Services services, QObject* parent = nullptr);
    ~DesktopController() override;

    [[nodiscard]] bool globalShortcutAvailable() const;
    [[nodiscard]] QString globalShortcutKey() const;
    [[nodiscard]] bool globalShortcut() const { return globalShortcut_; }
    void setGlobalShortcut(bool on);
    [[nodiscard]] bool globalShortcutRefused() const { return shortcutRefused_; }
    [[nodiscard]] bool focusMode() const { return focusMode_; }
    void setFocusMode(bool on);

    [[nodiscard]] bool notificationsAvailable() const;
    [[nodiscard]] QString notificationsUnavailableReason() const;
    [[nodiscard]] bool paused() const;
    [[nodiscard]] QString pausedText() const;
    [[nodiscard]] bool trayAvailable() const;
    [[nodiscard]] QString trayStyle() const;
    [[nodiscard]] bool trayShown() const { return trayShown_; }
    void setTrayShown(bool);
    [[nodiscard]] bool closingKeepsRunning() const;
    [[nodiscard]] bool closeToTray() const { return closeToTray_; }
    void setCloseToTray(bool);
    [[nodiscard]] bool startAtLoginAvailable() const;
    [[nodiscard]] QString startAtLoginReason() const;
    [[nodiscard]] bool startAtLogin() const;
    void setStartAtLogin(bool);
    [[nodiscard]] bool startAtLoginNeedsApproval() const;
    [[nodiscard]] QString startAtLoginError() const { return startAtLoginError_; }
    [[nodiscard]] int badgeCount() const { return badgeCount_; }

    Q_INVOKABLE void pauseForAnHour();
    Q_INVOKABLE void resumeNotifications();
    /// A click on a desktop notification (or a row in the popover): the
    /// window comes forward and the target opens.
    Q_INVOKABLE void activate(const QString& target);
    /// Select the monitor and set the bounded geometry before showing the window.
    Q_INVOKABLE [[nodiscard]] QRect preparePopover(QWindow* window, int width, int height) const;
    struct PopoverPlacement {
        int screenIndex;
        QRect geometry;
    };
    /// All coordinates are Qt logical desktop coordinates, including the cursor.
    [[nodiscard]] static PopoverPlacement popoverPlacement(
        const QList<QRect>& screens, const QList<QRect>& workAreas, int primary,
        const QRect& icon, const QPoint& cursor, bool cursorFirst, bool topTray,
        const QSize& preferred);
    Q_INVOKABLE void openLoginItems();
    /// The main window is being closed: true when it should only hide —
    /// macOS always; elsewhere with "Close to tray" on and the tray shown.
    /// The first time it hides to the tray, the tray says where it went.
    Q_INVOKABLE bool keepRunningOnClose();
    /// A login launch (--background) starts with no window, where the tray
    /// is there to bring it back.
    [[nodiscard]] bool startHidden(bool backgroundArgument) const;

    /// Tests: whether the application is in front, and the time.
    void setAppActiveProvider(std::function<bool()>);
    void setClock(std::function<QDateTime()>);

Q_SIGNALS:
    void changed();
    void showWindowRequested();
    void activitiesRequested();
    /// The year in review ("year") or the moderators' desk ("report").
    void eventRequested(const QString& kind);
    void composeRequested();
    void popoverRequested();
    void quitRequested();
    /// macOS: the Dock icon was clicked while no window was shown.
    void reopenRequested();

private:
    void evaluate(const QList<models::Notification>& page);
    /// The buttons on a notification: what they do, and what comes of it.
    void wireActions();
    /// The digest and the hourly bundle: what waits, and since when.
    [[nodiscard]] DeliveryPlan deliveryPlan() const;
    void loadDelivery();
    void deliveryChanged();
    void noteDelivered(const NotifierDecision&, const QDateTime& now);
    void postFor(const QString& accountId, platform::DesktopNotification n);
    void accountChanged();
    void updateBadge();
    void rebuildMenus();
    void schedulePauseEnd();
    void onTrayMenu(const QString& id);

    SessionController* session_ = nullptr;
    NotificationModel* notes_ = nullptr;
    Services services_;
    NotificationResponder* responder_ = nullptr;
    std::function<bool()> appActive_;
    std::function<QDateTime()> clock_;
    QString accountKey_;
    QHash<QString, int> raised_;
    QList<models::Notification> lastPage_;
    QList<models::Notification> waiting_;
    DeliveryPlan delivery_;
    QTimer deliveryTimer_;
    bool trayShown_ = false;
    bool closeToTray_ = true;
    QDateTime pausedUntil_;
    QTimer pauseTimer_;
    QString startAtLoginError_;
    int badgeCount_ = 0;
    bool globalShortcut_ = false;
    bool shortcutRefused_ = false;
    bool focusMode_ = false;
};

}  // namespace aloha::ui
