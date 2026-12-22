// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/NotificationService.h"

#include "aloha/platform/TrayService.h"

namespace aloha::platform {

NotificationService::~NotificationService() = default;

NullNotificationService::NullNotificationService(QString reason, QObject* parent)
    : NotificationService(parent), reason_(std::move(reason))
{
}

TrayNotificationService::TrayNotificationService(TrayService* tray, QObject* parent)
    : NotificationService(parent), tray_(tray)
{
    if (tray_ != nullptr) {
        connect(tray_, &TrayService::messageClicked, this, [this] {
            if (!lastTarget_.isEmpty()) {
                Q_EMIT activated(lastTarget_);
            }
        });
    }
}

bool TrayNotificationService::available() const
{
    return tray_ != nullptr && tray_->available() && tray_->isVisible();
}

QString TrayNotificationService::unavailableReason() const
{
    if (available()) {
        return {};
    }
    return tray_ != nullptr && tray_->available()
        ? QObject::tr("Notifications appear from the tray icon, which is switched off.")
        : QObject::tr("This desktop has no notification service and no tray.");
}

void TrayNotificationService::post(const DesktopNotification& n)
{
    if (tray_ == nullptr) {
        return;
    }
    const QString body = n.subtitle.isEmpty()
        ? n.body
        : n.subtitle + QLatin1Char('\n') + n.body;
    if (tray_->showMessage(n.title, body)) {
        lastKey_ = n.key;
        lastTarget_ = n.target;
    }
}

void TrayNotificationService::withdraw(const QString& key)
{
    // A balloon cannot be taken back; it is only forgotten, so a late click
    // on it does not open something already dealt with.
    if (key == lastKey_) {
        lastKey_.clear();
        lastTarget_.clear();
    }
}

#if defined(Q_OS_MACOS)
std::unique_ptr<NotificationService> createMacNotificationService();   // _mac.mm
#elif defined(Q_OS_LINUX)
std::unique_ptr<NotificationService> createFreedesktopNotificationService(TrayService*);
#elif defined(Q_OS_WIN)
std::unique_ptr<NotificationService> createWindowsNotificationService(TrayService*);
#endif

std::unique_ptr<NotificationService> NotificationService::create(TrayService* tray)
{
#if defined(Q_OS_MACOS)
    // A bare executable (no .app around it) has no bundle identifier, and
    // UNUserNotificationCenter refuses such a process outright; the Mac
    // implementation is then not created at all, and Settings says why.
    if (auto mac = createMacNotificationService()) {
        return mac;
    }
    Q_UNUSED(tray)
    return std::make_unique<NullNotificationService>(
        QObject::tr("This copy of Aloha Social is not an installed app, so macOS "
                    "does not let it show notifications."));
#elif defined(Q_OS_LINUX)
    return createFreedesktopNotificationService(tray);
#else
#if defined(Q_OS_WIN)
    if (auto windows = createWindowsNotificationService(tray)) {
        return windows;
    }
#endif
    if (tray != nullptr) {
        return std::make_unique<TrayNotificationService>(tray);
    }
    return std::make_unique<NullNotificationService>(
        QObject::tr("Notifications are not available on this system."));
#endif
}

}  // namespace aloha::platform
