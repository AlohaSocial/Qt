// SPDX-License-Identifier: GPL-3.0-or-later
// G65 — org.freedesktop.Notifications over the session bus (the Desktop
// Notifications Specification 1.2). 09 §3: the daemon's capabilities are read
// once; a click arrives as ActionInvoked("default"), which every daemon that
// advertises "actions" sends. Where no daemon answers, the tray balloon is
// the fallback. tst_AlohaLinuxDesktop runs it against a stand-in daemon.

#include "aloha/platform/NotificationService.h"
#include "aloha/platform/TrayService.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QHash>
#include <QVariantMap>

namespace aloha::platform {
namespace {

const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
const QString kInterface = QStringLiteral("org.freedesktop.Notifications");

class FreedesktopNotificationService : public NotificationService {
    Q_OBJECT

public:
    FreedesktopNotificationService()
        : bus_(QDBusConnection::sessionBus()),
          daemon_(kService, kPath, kInterface, bus_)
    {
        const QDBusReply<QStringList> caps = daemon_.call(QStringLiteral("GetCapabilities"));
        // The call also starts a daemon that is D-Bus activated rather
        // than running; an answer is what makes the service usable.
        reachable_ = caps.isValid();
        if (reachable_) {
            capabilities_ = caps.value();
        }
        bus_.connect(kService, kPath, kInterface, QStringLiteral("ActionInvoked"), this,
                     SLOT(onActionInvoked(uint,QString)));
        // Sent just before ActionInvoked by daemons on Wayland.
        bus_.connect(kService, kPath, kInterface, QStringLiteral("ActivationToken"), this,
                     SLOT(onActivationToken(uint,QString)));
        bus_.connect(kService, kPath, kInterface, QStringLiteral("NotificationClosed"), this,
                     SLOT(onClosed(uint,uint)));
    }

    [[nodiscard]] bool available() const override { return reachable_; }
    [[nodiscard]] QString unavailableReason() const override
    {
        return available() ? QString()
                           : QObject::tr("No notification service is running on this desktop.");
    }

    void post(const DesktopNotification& n) override
    {
        QStringList actions;
        if (capabilities_.contains(QLatin1String("actions"))) {
            actions << QStringLiteral("default") << QObject::tr("Open");
        }
        QVariantMap hints;
        // 08 §5 — normal for mentions, low for likes, boosts and follows.
        hints.insert(QStringLiteral("urgency"), QVariant::fromValue<uchar>(n.urgent ? 1 : 0));
        hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("com.nextcloud.AlohaSocial"));
        if (!n.threadId.isEmpty()) {
            hints.insert(QStringLiteral("x-aloha-thread"), n.threadId);
        }
        QString body = n.subtitle.isEmpty() ? n.body : n.subtitle + QLatin1Char('\n') + n.body;
        if (capabilities_.contains(QLatin1String("body-markup"))) {
            body = body.toHtmlEscaped();   // the subtitle is a handle, someone's text too
        }
        const uint replaces = ids_.value(n.key, 0);
        QDBusPendingCall call = daemon_.asyncCall(
            QStringLiteral("Notify"), QStringLiteral("Aloha Social"), replaces, QString(),
            n.title, body, actions, hints, -1);
        auto* watcher = new QDBusPendingCallWatcher(call, this);
        const QString key = n.key;
        const QString target = n.target;
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, key, target](QDBusPendingCallWatcher* w) {
                    const QDBusPendingReply<uint> reply = *w;
                    if (reply.isValid()) {
                        ids_.insert(key, reply.value());
                        targets_.insert(reply.value(), target);
                    }
                    w->deleteLater();
                });
    }

    void withdraw(const QString& key) override
    {
        const uint id = ids_.take(key);
        if (id != 0) {
            targets_.remove(id);
            daemon_.asyncCall(QStringLiteral("CloseNotification"), id);
        }
    }

private Q_SLOTS:
    void onActionInvoked(uint id, const QString& action)
    {
        Q_UNUSED(action)
        const QString target = targets_.value(id);
        if (!target.isEmpty()) {
            Q_EMIT activated(target);
        }
    }

    void onActivationToken(uint id, const QString& token)
    {
        // Wayland lets a window come forward only with a token from the
        // click; Qt takes it from here when the window is activated.
        if (targets_.contains(id) && !token.isEmpty()) {
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        }
    }

    void onClosed(uint id, uint reason)
    {
        Q_UNUSED(reason)
        targets_.remove(id);
        for (auto it = ids_.begin(); it != ids_.end(); ++it) {
            if (it.value() == id) {
                ids_.erase(it);
                break;
            }
        }
    }

private:
    QDBusConnection bus_;
    QDBusInterface daemon_;
    QStringList capabilities_;
    bool reachable_ = false;
    QHash<QString, uint> ids_;
    QHash<uint, QString> targets_;
};

}  // namespace

std::unique_ptr<NotificationService> createFreedesktopNotificationService(TrayService* tray)
{
    if (QDBusConnection::sessionBus().isConnected()) {
        auto service = std::make_unique<FreedesktopNotificationService>();
        if (service->available()) {
            return service;
        }
    }
    if (tray != nullptr) {
        return std::make_unique<TrayNotificationService>(tray);
    }
    return std::make_unique<NullNotificationService>(
        QObject::tr("No notification service is running on this desktop."));
}

}  // namespace aloha::platform

#include "NotificationService_linux.moc"
