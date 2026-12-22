// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalRequest.h"

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRandomGenerator>

namespace aloha::platform {

const QString PortalRequest::kService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString PortalRequest::kPath = QStringLiteral("/org/freedesktop/portal/desktop");

PortalRequest::PortalRequest(QObject* context, Answer answer)
    : QObject(context), answer_(std::move(answer))
{
}

QString PortalRequest::token()
{
    return QStringLiteral("aloha%1").arg(QRandomGenerator::global()->generate());
}

bool PortalRequest::offers(const QString& interface)
{
    QDBusMessage get = QDBusMessage::createMethodCall(
        kService, kPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    get << interface << QStringLiteral("version");
    return QDBusConnection::sessionBus().call(get, QDBus::Block, 500).type()
        == QDBusMessage::ReplyMessage;
}

void PortalRequest::listenOn(const QString& path)
{
    path_ = path;
    QDBusConnection::sessionBus().connect(kService, path,
                                          QStringLiteral("org.freedesktop.portal.Request"),
                                          QStringLiteral("Response"), this,
                                          SLOT(onResponse(uint,QVariantMap)));
}

void PortalRequest::call(const QString& interface, const QString& method,
                         const QVariantList& arguments, QVariantMap options, QObject* context,
                         Answer answer)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    auto* request = new PortalRequest(context, std::move(answer));
    const QString handleToken = token();
    options.insert(QStringLiteral("handle_token"), handleToken);
    // The Request object's path follows from the token, so the answer cannot
    // arrive before anyone listens.
    QString sender = bus.baseService().mid(1);
    sender.replace(u'.', u'_');
    request->listenOn(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
                          .arg(sender, handleToken));

    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, interface, method);
    message.setArguments(arguments + QVariantList{options});
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), request);
    connect(watcher, &QDBusPendingCallWatcher::finished, request,
            [request](QDBusPendingCallWatcher* w) {
                const QDBusPendingReply<QDBusObjectPath> reply = *w;
                if (reply.isError()) {
                    request->finish(false, {});
                } else if (reply.value().path() != request->path_) {
                    // A portal from before 0.9 picks a path of its own.
                    request->listenOn(reply.value().path());
                }
            });
}

void PortalRequest::onResponse(uint response, const QVariantMap& results)
{
    finish(response == 0, results);
}

void PortalRequest::finish(bool granted, const QVariantMap& results)
{
    if (const Answer answer = std::exchange(answer_, {})) {
        answer(granted, results);
    }
    deleteLater();
}

}  // namespace aloha::platform
