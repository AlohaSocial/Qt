// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/SingleInstance.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QLocalSocket>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace aloha::platform {
namespace {

// Rides along as the last argument, so an older copy still running reads the
// rest as ever and ignores an option it does not know.
const QString kActivationToken = QStringLiteral("--activation-token=");

}  // namespace

SingleInstance::SingleInstance(const QString& key, QObject* parent) : QObject(parent)
{
    // Short and per-user: a socket name is a path on Unix, with a length
    // limit, and two people on one machine each get their own app.
    const QByteArray user = qgetenv("USER").isEmpty() ? qgetenv("USERNAME") : qgetenv("USER");
    name_ = QStringLiteral("aloha-")
          + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8() + user,
                                                         QCryptographicHash::Sha1).toHex().left(16));
    connect(&server_, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* socket = server_.nextPendingConnection()) {
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                QDataStream in(socket);
                in.startTransaction();
                QStringList arguments;
                in >> arguments;
                if (!in.commitTransaction()) {
                    return;   // the rest is still on its way
                }
                if (!arguments.isEmpty() && arguments.constLast().startsWith(kActivationToken)) {
                    // Wayland: the right to come forward that the desktop gave
                    // the launch. Qt takes it from the environment.
                    qputenv("XDG_ACTIVATION_TOKEN",
                            arguments.takeLast().mid(kActivationToken.size()).toUtf8());
                }
                Q_EMIT received(arguments);
                socket->disconnectFromServer();
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

bool SingleInstance::forwardToRunning(const QStringList& arguments, int timeoutMs)
{
    QLocalSocket socket;
    socket.connectToServer(name_);
    if (!socket.waitForConnected(timeoutMs)) {
        return false;
    }
    QStringList handedOver = arguments;
    if (const QString token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN"); !token.isEmpty()) {
        handedOver << kActivationToken + token;
    }
#ifdef Q_OS_WIN
    // This launch may bring a window to the front, the running copy may not
    // unless it is allowed to.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    QByteArray block;
    QDataStream out(&block, QIODevice::WriteOnly);
    out << handedOver;
    socket.write(block);
    socket.waitForBytesWritten(timeoutMs);
    socket.waitForDisconnected(timeoutMs);
    return true;
}

bool SingleInstance::listen()
{
    // A crashed earlier run may have left the socket file behind.
    QLocalServer::removeServer(name_);
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    return server_.listen(name_);
}

}  // namespace aloha::platform
