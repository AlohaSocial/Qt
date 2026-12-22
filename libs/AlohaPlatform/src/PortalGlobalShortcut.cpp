// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalGlobalShortcut.h"

#include "PortalRequest.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QList>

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

const QString kInterface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
const QString kSession = QStringLiteral("org.freedesktop.portal.Session");
const QString kShortcutId = QStringLiteral("new-post");

}  // namespace

PortalGlobalShortcut::PortalGlobalShortcut()
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<QList<PortalShortcut>>();
}

PortalGlobalShortcut::~PortalGlobalShortcut()
{
    close();
}

bool PortalGlobalShortcut::available() const
{
    // Asked when it matters rather than at start, and asked again after a
    // no: the portal may only have been starting.
    if (!available_) {
        available_ = PortalRequest::offers(kInterface);
    }
    return available_;
}

QString PortalGlobalShortcut::keyText() const
{
    return assigned_.isEmpty() ? GlobalShortcut::keyText() : assigned_;
}

bool PortalGlobalShortcut::setEnabled(bool enabled)
{
    enabled_ = enabled;
    if (!enabled) {
        close();
        return true;
    }
    if (!available()) {
        return false;
    }
    if (session_.isEmpty()) {
        open();
    }
    return true;
}

void PortalGlobalShortcut::settle(bool granted)
{
    if (!granted) {
        close();
    }
    Q_EMIT resolved(granted);
}

void PortalGlobalShortcut::open()
{
    const int attempt = ++attempt_;
    PortalRequest::call(
        kInterface, QStringLiteral("CreateSession"), {},
        {{QStringLiteral("session_handle_token"), PortalRequest::token()}}, this,
        [this, attempt](bool granted, const QVariantMap& results) {
            const QVariant handle = results.value(QStringLiteral("session_handle"));
            const QString session = handle.canConvert<QDBusObjectPath>()
                                        ? handle.value<QDBusObjectPath>().path()
                                        : handle.toString();
            if (attempt != attempt_) {
                return;
            }
            if (!granted || session.isEmpty()) {
                settle(false);
                return;
            }
            session_ = session;
            QDBusConnection bus = QDBusConnection::sessionBus();
            bus.connect(PortalRequest::kService, PortalRequest::kPath, kInterface,
                        QStringLiteral("Activated"), this,
                        SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
            bus.connect(PortalRequest::kService, session_, kSession, QStringLiteral("Closed"), this,
                        SLOT(onSessionClosed()));
            bind();
        });
}

void PortalGlobalShortcut::bind()
{
    const QList<PortalShortcut> shortcuts{
        {kShortcutId, {{QStringLiteral("description"), tr("New post in Aloha Social")},
                       {QStringLiteral("preferred_trigger"), QStringLiteral("CTRL+ALT+n")}}}};
    const int attempt = attempt_;
    PortalRequest::call(
        kInterface, QStringLiteral("BindShortcuts"),
        {QVariant::fromValue(QDBusObjectPath(session_)), QVariant::fromValue(shortcuts), QString()},
        {}, this, [this, attempt](bool granted, const QVariantMap& results) {
            if (attempt != attempt_) {
                return;
            }
            const QVariant answer = results.value(QStringLiteral("shortcuts"));
            // Which shortcuts it bound; one that does not say bound them all.
            bool ours = !answer.isValid();
            if (answer.isValid()) {
                const auto bound = qdbus_cast<QList<PortalShortcut>>(answer.value<QDBusArgument>());
                for (const PortalShortcut& shortcut : bound) {
                    if (shortcut.id == kShortcutId) {
                        ours = true;
                        assigned_ = shortcut.properties.value(QStringLiteral("trigger_description"))
                                        .toString();
                    }
                }
            }
            settle(granted && ours);
        });
}

void PortalGlobalShortcut::close()
{
    ++attempt_;
    assigned_.clear();
    if (session_.isEmpty()) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.disconnect(PortalRequest::kService, PortalRequest::kPath, kInterface,
                   QStringLiteral("Activated"), this,
                   SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    bus.disconnect(PortalRequest::kService, session_, kSession, QStringLiteral("Closed"), this,
                   SLOT(onSessionClosed()));
    bus.asyncCall(QDBusMessage::createMethodCall(PortalRequest::kService, session_, kSession,
                                                 QStringLiteral("Close")));
    session_.clear();
}

void PortalGlobalShortcut::onActivated(const QDBusObjectPath& session, const QString& id,
                                       qulonglong, const QVariantMap& options)
{
    if (!enabled_ || session.path() != session_ || id != kShortcutId) {
        return;
    }
    // Wayland lets a window come forward only with a token from the event
    // that asked for it; Qt takes it from here.
    const QByteArray token = options.value(QStringLiteral("activation_token")).toString().toUtf8();
    if (!token.isEmpty()) {
        qputenv("XDG_ACTIVATION_TOKEN", token);
    }
    Q_EMIT activated();
}

void PortalGlobalShortcut::onSessionClosed()
{
    // By the desktop: the shortcut was taken away in its settings.
    session_.clear();
    settle(false);
}

}  // namespace aloha::platform
