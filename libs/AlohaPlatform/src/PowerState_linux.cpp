// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/PowerState.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

namespace aloha::platform {

bool PowerState::saving()
{
    // power-profiles-daemon, or whatever answers under its name. The answer
    // is for the next call; without the service it stays false.
    static bool lastAnswer = false;
    static bool asking = false;
    if (!asking && QCoreApplication::instance() != nullptr
        && QDBusConnection::systemBus().isConnected()) {
        asking = true;
        QDBusMessage ask = QDBusMessage::createMethodCall(
            QStringLiteral("net.hadess.PowerProfiles"),
            QStringLiteral("/net/hadess/PowerProfiles"),
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        ask << QStringLiteral("net.hadess.PowerProfiles") << QStringLiteral("ActiveProfile");
        auto* watcher = new QDBusPendingCallWatcher(
            QDBusConnection::systemBus().asyncCall(ask, 3000), QCoreApplication::instance());
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher] {
            const QDBusPendingReply<QDBusVariant> reply = *watcher;
            lastAnswer = !reply.isError()
                      && reply.value().variant().toString() == QLatin1String("power-saver");
            asking = false;
            watcher->deleteLater();
        });
    }
    return lastAnswer;
}

}  // namespace aloha::platform
