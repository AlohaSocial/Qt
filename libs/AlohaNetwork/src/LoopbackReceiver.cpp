// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/LoopbackReceiver.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

namespace aloha::network {
namespace {

// A small self-contained page. No network references: it must render with the
// loopback socket already closing, and it must not phone anywhere.
QByteArray responsePage(bool success)
{
    const QByteArray title = success ? "You're signed in" : "Something went wrong";
    const QByteArray body  = success
        ? "You can close this tab and return to Aloha Social."
        : "Return to Aloha Social and try again.";
    QByteArray html =
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<title>Aloha Social</title><style>"
        "body{font-family:system-ui,-apple-system,Segoe UI,sans-serif;"
        "display:flex;align-items:center;justify-content:center;height:100vh;"
        "margin:0;background:#faf7f5;color:#2b2320}"
        "main{text-align:center;max-width:26rem;padding:2rem}"
        "h1{font-size:1.25rem;margin:0 0 .5rem}p{margin:0;opacity:.75}"
        "@media(prefers-color-scheme:dark){body{background:#1a1614;color:#f2ece8}}"
        "</style></head><body><main><h1>";
    html += title;
    html += "</h1><p>";
    html += body;
    html += "</p></main></body></html>";

    QByteArray out = "HTTP/1.1 200 OK\r\n"
                     "Content-Type: text/html; charset=utf-8\r\n"
                     "Connection: close\r\n"
                     "Content-Length: ";
    out += QByteArray::number(html.size());
    out += "\r\n\r\n";
    out += html;
    return out;
}

}  // namespace

LoopbackReceiver::LoopbackReceiver(QObject* parent) : QObject(parent) {}

LoopbackReceiver::~LoopbackReceiver() = default;

QStringList LoopbackReceiver::candidateRedirectUris()
{
    QStringList uris;
    for (quint16 port = kFirstPort; port <= kLastPort; ++port) {
        uris << QStringLiteral("http://127.0.0.1:%1/oauth-callback").arg(port);
    }
    uris << customSchemeRedirectUri();
    return uris;
}

QString LoopbackReceiver::customSchemeRedirectUri()
{
    return QStringLiteral("alohasocial://oauth-callback");
}

std::optional<QUrl> LoopbackReceiver::listen()
{
    server_ = std::make_unique<QTcpServer>();
    connect(server_.get(), &QTcpServer::newConnection,
            this, &LoopbackReceiver::handleConnection);

    for (quint16 port = kFirstPort; port <= kLastPort; ++port) {
        if (server_->listen(QHostAddress::LocalHost, port)) {
            timeout_ = std::make_unique<QTimer>();
            timeout_->setSingleShot(true);
            timeout_->setInterval(kTimeoutSeconds * 1000);
            connect(timeout_.get(), &QTimer::timeout, this, [this] {
                stop();
                Q_EMIT failed(tr("Timed out waiting for the browser."));
            });
            timeout_->start();
            return QUrl(QStringLiteral("http://127.0.0.1:%1/oauth-callback").arg(port));
        }
    }
    server_.reset();
    return std::nullopt;
}

void LoopbackReceiver::stop()
{
    if (timeout_) {
        timeout_->stop();
    }
    if (server_) {
        server_->close();
    }
}

void LoopbackReceiver::handleConnection()
{
    QTcpSocket* socket = server_ ? server_->nextPendingConnection() : nullptr;
    if (socket == nullptr) {
        return;
    }
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);

    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        const QByteArray request = socket->readAll();
        const qsizetype lineEnd = request.indexOf("\r\n");
        const QByteArray requestLine =
            lineEnd < 0 ? request : request.left(lineEnd);

        // "GET /oauth-callback?code=…&state=… HTTP/1.1"
        const QList<QByteArray> parts = requestLine.split(' ');
        bool ok = false;
        QUrl callback;
        if (parts.size() >= 2 && parts.front() == "GET") {
            callback = QUrl(QStringLiteral("http://127.0.0.1%1")
                                .arg(QString::fromUtf8(parts.at(1))));
            ok = callback.path() == QLatin1String("/oauth-callback") && callback.hasQuery();
        }
        if (!ok) {
            // A favicon, a port scan, a preconnect: answered and forgotten.
            // The browser's real answer is still to come.
            socket->write("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
            socket->flush();
            socket->disconnectFromHost();
            return;
        }

        const bool refused = QUrlQuery(callback).hasQueryItem(QStringLiteral("error"));
        socket->write(responsePage(!refused));
        socket->flush();
        socket->disconnectFromHost();

        // Accept exactly one request, then stop: a browser that retries, or a
        // stray local probe, must not be able to feed a second code in.
        stop();
        Q_EMIT redirectReceived(callback);
    });
}

}  // namespace aloha::network
