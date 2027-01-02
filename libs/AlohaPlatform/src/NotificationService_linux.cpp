// SPDX-License-Identifier: GPL-3.0-or-later
// G65 — org.freedesktop.Notifications over the session bus (the Desktop
// Notifications Specification 1.2). 09 §3: the daemon's capabilities are read
// once; a click arrives as ActionInvoked("default"), which every daemon that
// advertises "actions" sends. Where no daemon answers, the tray balloon is
// the fallback. tst_AlohaLinuxDesktop runs it against a stand-in daemon.

#include "aloha/platform/NotificationService.h"
#include "aloha/platform/TrayService.h"
#include "PortalRequest.h"

#include <QDBusMetaType>
#include <QFile>
#include <QSet>
#include <QUuid>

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

const QString kInlineReply = QStringLiteral("inline-reply");

const QString kNotificationPortal = QStringLiteral("org.freedesktop.portal.Notification");

// Portal actions are application-local signals, not app.* actions that would
// require activation of a D-Bus service after the application has quit.
class PortalNotificationService final : public NotificationService {
    Q_OBJECT
    struct Shown {
        QString target;
        QString payload;
        QSet<QString> actions;
    };
public:
    PortalNotificationService() : bus_(QDBusConnection::sessionBus())
    {
        qDBusRegisterMetaType<QList<QVariantMap>>();
        reachable_ = PortalRequest::offers(kNotificationPortal);
        bus_.connect(PortalRequest::kService, PortalRequest::kPath, kNotificationPortal,
                     QStringLiteral("ActionInvoked"), this, SLOT(onAction(QString,QString,QVariantList)));
    }
    ~PortalNotificationService() override
    {
        // The portal outlives the process. This application cannot handle
        // clicks once stopped, so do not leave actionable stale notifications.
        for (const QString& id : ids_) {
            remove(id);
        }
    }
    bool available() const override { return reachable_; }
    QString unavailableReason() const override
    {
        return reachable_ ? QString() : QObject::tr("Your desktop did not allow notifications through the portal.");
    }
    void post(const DesktopNotification& n) override
    {
        // Do not fall back to the host daemon (nor to tray balloons) when
        // the portal refuses a sandboxed app's request.
        if (!reachable_) {
            reachable_ = PortalRequest::offers(kNotificationPortal);
            if (!reachable_) {
                return;
            }
            Q_EMIT availabilityChanged();
        }
        // An opaque ID changes between launches, but is stable for the same
        // key in this process. No account IDs or payloads are exported.
        const QString id = ids_.value(n.key, QUuid::createUuid().toString(QUuid::WithoutBraces));
        ids_.insert(n.key, id);
        Shown shown{n.target, n.payload, {}};
        QVariantMap fields{{QStringLiteral("title"), n.title},
                           {QStringLiteral("body"), n.subtitle.isEmpty() ? n.body : n.subtitle + u'\n' + n.body},
                           {QStringLiteral("priority"), n.urgent ? QStringLiteral("normal") : QStringLiteral("low")}};
        if (!n.target.isEmpty()) {
            fields.insert(QStringLiteral("default-action"), QStringLiteral("default"));
        }
        QList<QVariantMap> buttons;
        for (const NotificationAction& action : n.actions) {
            if (action.id.isEmpty() || action.id.startsWith(QLatin1String("app.")) || action.id == QLatin1String("default")) {
                continue;
            }
            // V1 has no inline text input. A button with no text supplied
            // is interpreted by the caller as opening the conversation.
            buttons.append({{QStringLiteral("label"), action.title}, {QStringLiteral("action"), action.id}});
            shown.actions.insert(action.id);
        }
        if (!buttons.isEmpty()) {
            fields.insert(QStringLiteral("buttons"), QVariant::fromValue(buttons));
        }
        shown_.insert(id, shown);
        const auto generation = ++serial_;
        generations_.insert(id, generation);
        QDBusMessage message = QDBusMessage::createMethodCall(PortalRequest::kService, PortalRequest::kPath,
                                                               kNotificationPortal, QStringLiteral("AddNotification"));
        message << id << fields;
        auto* watcher = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, id, generation](QDBusPendingCallWatcher* w) {
                    const QDBusPendingReply<> reply = *w;
                    if (reply.isError() && generations_.value(id) == generation) {
                        shown_.remove(id);
                        reachable_ = false;
                        Q_EMIT availabilityChanged();
                    }
                    w->deleteLater();
                });
    }
    void withdraw(const QString& key) override
    {
        const QString id = ids_.take(key);
        shown_.remove(id);
        generations_.remove(id);
        if (!id.isEmpty()) {
            remove(id);
        }
    }
private Q_SLOTS:
    void onAction(const QString& id, const QString& action, const QVariantList& parameters)
    {
        const auto it = shown_.constFind(id);
        if (it == shown_.cend()) {
            return;
        }
        const Shown shown = *it;
        if (action == QLatin1String("default") && !shown.target.isEmpty()) {
            // V2 supplies an activation token in platform-data. We place it
            // in the environment only for a known notification being opened.
            for (const QVariant& parameter : parameters) {
                const QVariantMap map = qdbus_cast<QVariantMap>(parameter);
                const QString token = map.value(QStringLiteral("activation-token")).toString();
                if (!token.isEmpty()) {
                    qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
                    break;
                }
            }
            Q_EMIT activated(shown.target);
        } else if (shown.actions.contains(action)) {
            Q_EMIT actionTriggered(action, shown.payload, QString());
        }
    }
private:
    void remove(const QString& id)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(PortalRequest::kService, PortalRequest::kPath,
                                                               kNotificationPortal, QStringLiteral("RemoveNotification"));
        message << id;
        bus_.asyncCall(message);
    }
    QDBusConnection bus_;
    bool reachable_ = false;
    QHash<QString, QString> ids_;
    QHash<QString, Shown> shown_;
    QHash<QString, quint64> generations_;
    quint64 serial_ = 0;
};

class FreedesktopNotificationService : public NotificationService {
    Q_OBJECT

    /// What is needed when it is clicked or answered.
    struct Shown {
        QString target;
        QString payload;
        QString replyAction;
    };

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
        // KDE's and others' inline reply: the words come in a signal of
        // their own.
        bus_.connect(kService, kPath, kInterface, QStringLiteral("NotificationReplied"), this,
                     SLOT(onReplied(uint,QString)));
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
        Shown shown{n.target, n.payload, {}};
        if (!actions.isEmpty()) {
            for (const NotificationAction& a : n.actions) {
                if (a.textInput && capabilities_.contains(kInlineReply)) {
                    // The daemon knows the field by this name, and no other.
                    actions << kInlineReply << a.title;
                    hints.insert(QStringLiteral("x-kde-reply-placeholder-text"), a.placeholder);
                    hints.insert(QStringLiteral("x-kde-reply-submit-button-text"), a.sendTitle);
                    shown.replyAction = a.id;
                } else {
                    // Without a field, Reply opens the thread to write in.
                    actions << a.id << a.title;
                }
            }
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
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, key, shown](QDBusPendingCallWatcher* w) {
                    const QDBusPendingReply<uint> reply = *w;
                    if (reply.isValid()) {
                        ids_.insert(key, reply.value());
                        shown_.insert(reply.value(), shown);
                    }
                    w->deleteLater();
                });
    }

    void withdraw(const QString& key) override
    {
        const uint id = ids_.take(key);
        if (id != 0) {
            shown_.remove(id);
            daemon_.asyncCall(QStringLiteral("CloseNotification"), id);
        }
    }

private Q_SLOTS:
    void onActionInvoked(uint id, const QString& action)
    {
        const auto it = shown_.constFind(id);
        if (it == shown_.cend()) {
            return;   // another app's: the signal goes to everybody
        }
        const Shown shown = *it;
        if (action == QLatin1String("default")) {
            if (!shown.target.isEmpty()) {
                Q_EMIT activated(shown.target);
            }
            return;
        }
        Q_EMIT actionTriggered(action == kInlineReply ? shown.replyAction : action,
                               shown.payload, QString());
    }

    void onReplied(uint id, const QString& text)
    {
        const auto it = shown_.constFind(id);
        if (it != shown_.cend() && !it->replyAction.isEmpty()) {
            const Shown shown = *it;
            Q_EMIT actionTriggered(shown.replyAction, shown.payload, text);
        }
    }

    void onActivationToken(uint id, const QString& token)
    {
        // Wayland lets a window come forward only with a token from the
        // click; Qt takes it from here when the window is activated.
        if (shown_.contains(id) && !token.isEmpty()) {
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        }
    }

    void onClosed(uint id, uint reason)
    {
        Q_UNUSED(reason)
        shown_.remove(id);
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
    QHash<uint, Shown> shown_;
};

}  // namespace

std::unique_ptr<NotificationService> createPortalNotificationService()
{
    return std::make_unique<PortalNotificationService>();
}

std::unique_ptr<NotificationService> createFreedesktopNotificationService(TrayService* tray)
{
    if (QFile::exists(QStringLiteral("/.flatpak-info"))
        || qEnvironmentVariable("SNAP_NAME") == QStringLiteral("aloha-social")) {
        return createPortalNotificationService();
    }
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
