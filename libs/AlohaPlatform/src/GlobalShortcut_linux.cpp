// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/GlobalShortcut.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QList>
#include <QRandomGenerator>
#include <QVariantMap>

// The XDG GlobalShortcuts portal (Plasma 6, GNOME 48 and later): open a
// session, ask for the shortcut — the desktop shows the person a dialog and
// may assign another key — and listen for Activated. Works on Wayland, where
// nothing may grab keys directly, and on X11 alike.

namespace {

struct PortalShortcut {
    QString id;
    QVariantMap properties;
};

QDBusArgument& operator<<(QDBusArgument& arg, const PortalShortcut& s)
{
    arg.beginStructure();
    arg << s.id << s.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, PortalShortcut& s)
{
    arg.beginStructure();
    arg >> s.id >> s.properties;
    arg.endStructure();
    return arg;
}

}  // namespace

Q_DECLARE_METATYPE(PortalShortcut)

namespace aloha::platform {
namespace {

const QString kService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kInterface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
const QString kRequest = QStringLiteral("org.freedesktop.portal.Request");
const QString kShortcutId = QStringLiteral("new-post");

class PortalGlobalShortcut final : public GlobalShortcut {
    Q_OBJECT
public:
    PortalGlobalShortcut()
    {
        qDBusRegisterMetaType<PortalShortcut>();
        qDBusRegisterMetaType<QList<PortalShortcut>>();
        QDBusConnectionInterface* bus = QDBusConnection::sessionBus().interface();
        available_ = bus != nullptr && bus->isServiceRegistered(kService);
    }

    bool setEnabled(bool enabled) override
    {
        enabled_ = enabled;
        if (!available_) {
            return false;
        }
        if (enabled && session_.isEmpty() && !creating_) {
            createSession();
        }
        // The portal has no "unbind": a disabled shortcut is ignored here,
        // and the session closes with the app.
        return true;
    }
    [[nodiscard]] bool available() const override { return available_; }

private Q_SLOTS:
    void onSessionCreated(uint response, const QVariantMap& results)
    {
        creating_ = false;
        if (response != 0) {
            return;
        }
        const QVariant handle = results.value(QStringLiteral("session_handle"));
        session_ = handle.canConvert<QDBusObjectPath>() ? handle.value<QDBusObjectPath>().path()
                                                         : handle.toString();
        QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("Activated"),
                                              this, SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
        bindShortcut();
    }

    void onActivated(const QDBusObjectPath& session, const QString& id, qulonglong, const QVariantMap&)
    {
        if (enabled_ && session.path() == session_ && id == kShortcutId) {
            Q_EMIT activated();
        }
    }

    void onBound(uint, const QVariantMap&) {}

private:
    /// The Request object a call will answer on, known before the call so
    /// the answer cannot arrive before anyone listens.
    QString requestPath(const QString& token) const
    {
        QString sender = QDBusConnection::sessionBus().baseService().mid(1);
        sender.replace(u'.', u'_');
        return QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    }

    static QString token()
    {
        return QStringLiteral("aloha%1").arg(QRandomGenerator::global()->generate());
    }

    void createSession()
    {
        creating_ = true;
        const QString handleToken = token();
        QDBusConnection::sessionBus().connect(kService, requestPath(handleToken), kRequest,
                                              QStringLiteral("Response"), this,
                                              SLOT(onSessionCreated(uint,QVariantMap)));
        QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface,
                                                           QStringLiteral("CreateSession"));
        call << QVariantMap{{QStringLiteral("handle_token"), handleToken},
                            {QStringLiteral("session_handle_token"), token()}};
        QDBusConnection::sessionBus().asyncCall(call);
    }

    void bindShortcut()
    {
        const QString handleToken = token();
        QDBusConnection::sessionBus().connect(kService, requestPath(handleToken), kRequest,
                                              QStringLiteral("Response"), this,
                                              SLOT(onBound(uint,QVariantMap)));
        const QList<PortalShortcut> shortcuts{
            {kShortcutId, {{QStringLiteral("description"), tr("New post in Aloha Social")},
                           {QStringLiteral("preferred_trigger"), QStringLiteral("CTRL+ALT+n")}}}};
        QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface,
                                                           QStringLiteral("BindShortcuts"));
        call << QVariant::fromValue(QDBusObjectPath(session_)) << QVariant::fromValue(shortcuts)
             << QString() << QVariantMap{{QStringLiteral("handle_token"), handleToken}};
        QDBusConnection::sessionBus().asyncCall(call);
    }

    QString session_;
    bool available_ = false;
    bool enabled_ = false;
    bool creating_ = false;
};

}  // namespace

std::unique_ptr<GlobalShortcut> GlobalShortcut::create()
{
    return std::make_unique<PortalGlobalShortcut>();
}

}  // namespace aloha::platform

#include "GlobalShortcut_linux.moc"
