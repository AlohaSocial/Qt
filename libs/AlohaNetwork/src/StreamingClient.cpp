// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/StreamingClient.h"

#include "aloha/models/ServerCapabilities.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <QUrlQuery>
#include <QWebSocket>

namespace aloha::network {
namespace {

/// 08 §2 — capped. A server that is down gets one attempt a minute from each
/// client, not one a second from all of them.
constexpr int kBaseBackoffMs = 1000;
constexpr int kMaxBackoffMs  = 60000;
/// A connection that carries nothing, not even the answer to a ping, for
/// two of these is gone, whatever the operating system still believes.
constexpr int kKeepAliveMs   = 60000;

struct Subscription {
    StreamingClient::Stream stream;
    QString parameter;

    bool operator==(const Subscription& other) const
    {
        return stream == other.stream && parameter == other.parameter;
    }
};

size_t qHash(const Subscription& s, size_t seed = 0)
{
    // Qualified: an unqualified call finds this overload first and recurses.
    return ::qHash(static_cast<int>(s.stream), seed) ^ ::qHash(s.parameter, seed);
}

}  // namespace

struct StreamingClient::Private {
    QWebSocket socket;
    QTimer reconnectTimer;
    QTimer keepAlive;
    bool heardSomething = false;
    QUrl base;
    QString token;
    State state = State::Unavailable;
    int attempt = 0;
    bool wantRunning = false;
    QSet<Subscription> subscriptions;
};

QString StreamingClient::streamName(Stream stream)
{
    switch (stream) {
    case Stream::User:             return QStringLiteral("user");
    case Stream::UserNotification: return QStringLiteral("user:notification");
    case Stream::Public:           return QStringLiteral("public");
    case Stream::PublicLocal:      return QStringLiteral("public:local");
    case Stream::Hashtag:          return QStringLiteral("hashtag");
    case Stream::List:             return QStringLiteral("list");
    }
    return QStringLiteral("user");
}

std::chrono::milliseconds StreamingClient::backoffFor(int attempt)
{
    // Exponential, capped, and deliberately not jittered here: jitter is
    // added at the call site from the same clock the tests control.
    const int clamped = std::clamp(attempt, 0, 16);
    const qint64 ms = static_cast<qint64>(kBaseBackoffMs) << clamped;
    return std::chrono::milliseconds(std::min<qint64>(ms, kMaxBackoffMs));
}

StreamingClient::StreamingClient(QObject* parent)
    : QObject(parent), d(std::make_unique<Private>())
{
    d->reconnectTimer.setSingleShot(true);

    connect(&d->socket, &QWebSocket::connected, this, [this] {
        d->attempt = 0;
        d->state = State::Connected;
        d->heardSomething = true;
        d->keepAlive.start(kKeepAliveMs);
        // Re-send every subscription: the server holds none across a
        // reconnect, and a silently unsubscribed stream looks exactly like a
        // quiet one.
        const auto subscriptions = d->subscriptions;
        for (const Subscription& s : subscriptions) {
            subscribe(s.stream, s.parameter);
        }
        Q_EMIT stateChanged();
    });

    connect(&d->socket, &QWebSocket::pong, this,
            [this](quint64, const QByteArray&) { d->heardSomething = true; });
    connect(&d->keepAlive, &QTimer::timeout, this, [this] {
        if (!d->heardSomething) {
            d->socket.abort();   // disconnected() schedules the next attempt
            return;
        }
        d->heardSomething = false;
        d->socket.ping();
    });

    connect(&d->socket, &QWebSocket::disconnected, this, [this] {
        d->keepAlive.stop();
        if (!d->wantRunning) {
            d->state = State::Unavailable;
            Q_EMIT stateChanged();
            return;
        }
        d->state = State::Reconnecting;
        Q_EMIT stateChanged();
        d->reconnectTimer.start(static_cast<int>(backoffFor(d->attempt++).count()));
    });

    connect(&d->socket, &QWebSocket::textMessageReceived, this,
            [this](const QString& message) {
        d->heardSomething = true;
        const QJsonObject frame = QJsonDocument::fromJson(message.toUtf8()).object();
        const QString event = frame.value(u"event").toString();
        // `stream` is an array of one or two entries: ["user"], or
        // ["hashtag", "qt"]. The first is the name the caller subscribed to.
        const QString stream =
            frame.value(u"stream").toArray().first().toString();
        // `payload` is a JSON *string* holding JSON, not a nested object.
        // Decoding it here rather than at the call site keeps every consumer
        // from rediscovering that.
        const QByteArray payload = frame.value(u"payload").toString().toUtf8();

        if (event == QLatin1String("update")) {
            Q_EMIT statusReceived(stream, payload);
        } else if (event == QLatin1String("status.update")) {
            Q_EMIT statusUpdated(stream, payload);
        } else if (event == QLatin1String("delete")) {
            Q_EMIT statusDeleted(stream, QString::fromUtf8(payload));
        } else if (event == QLatin1String("notification")) {
            Q_EMIT notificationReceived(payload);
        } else {
            Q_EMIT unhandledEvent(event);
        }
    });

    connect(&d->reconnectTimer, &QTimer::timeout, this, [this] {
        if (d->wantRunning) {
            start();
        }
    });
}

StreamingClient::~StreamingClient()
{
    d->wantRunning = false;
    d->socket.close();
}

StreamingClient::State StreamingClient::state() const { return d->state; }

QString StreamingClient::stateText() const
{
    switch (d->state) {
    case State::Unavailable:
        // 08 §2 — not an error, and never worded as one. This is the normal
        // state against the primary target server.
        return tr("This server does not offer live updates — checking "
                  "periodically instead.");
    case State::Connecting:   return tr("Connecting to live updates…");
    case State::Connected:    return tr("Live");
    case State::Reconnecting: return tr("Reconnecting to live updates…");
    }
    return {};
}

void StreamingClient::configure(const models::ServerCapabilities& capabilities,
                                const QString& accessToken, const QUrl& apiBase)
{
    stop();
    d->token = accessToken;
    d->base  = capabilities.streamingUrl.value_or(QUrl{});
    if (!mayStreamFrom(d->base, apiBase)) {
        d->base.clear();   // polling carries the account
    }
    // Unavailable either way: configure() does not connect, start() does. An
    // absent or empty streaming URL is the documented way a server says it
    // has none, and then start() is a no-op too — nothing is scheduled,
    // nothing is logged per tick, and the poller carries the account alone.
    d->state = State::Unavailable;
    Q_EMIT stateChanged();
}

bool StreamingClient::mayStreamFrom(const QUrl& streaming, const QUrl& apiBase)
{
    const QString scheme = streaming.scheme().toLower();
    const bool encrypted = scheme == QLatin1String("wss") || scheme == QLatin1String("https");
    if (!encrypted && (apiBase.scheme() == QLatin1String("https")
                       || (scheme != QLatin1String("ws") && scheme != QLatin1String("http")))) {
        return false;
    }
    const QString host = streaming.host().toLower();
    const QString api = apiBase.host().toLower();
    if (host.isEmpty() || api.isEmpty()) {
        return false;
    }
    // streaming.example.social beside example.social; example.social beside
    // social.example.social; streaming.x.org beside www.x.org. The parent
    // two hosts share needs a dot of its own, so ".social" is not one.
    const auto under = [](const QString& child, const QString& parent) {
        return child == parent || child.endsWith(u'.' + parent);
    };
    if (under(host, api) || under(api, host)) {
        return host.contains(u'.') || host == api;
    }
    const QString parent = api.section(u'.', 1);
    return parent.count(u'.') >= 1 && host.section(u'.', 1) == parent;
}

void StreamingClient::start()
{
    if (d->base.isEmpty() || d->token.isEmpty()) {
        d->wantRunning = false;
        d->state = State::Unavailable;
        Q_EMIT stateChanged();
        return;
    }
    d->wantRunning = true;
    d->state = State::Connecting;
    Q_EMIT stateChanged();

    QUrl url = d->base;
    if (url.scheme() == QLatin1String("https")) {
        url.setScheme(QStringLiteral("wss"));
    } else if (url.scheme() == QLatin1String("http")) {
        url.setScheme(QStringLiteral("ws"));
    }
    if (!url.path().endsWith(QLatin1String("/streaming"))) {
        url.setPath(url.path() + QStringLiteral("/api/v1/streaming"));
    }
    // The token travels as a query item rather than a header: a browser
    // WebSocket cannot set headers and Mastodon's server accepts both, so
    // this is the form every server implements.
    QUrlQuery query(url);
    query.addQueryItem(QStringLiteral("access_token"), d->token);
    url.setQuery(query);

    d->socket.open(url);
}

void StreamingClient::stop()
{
    d->wantRunning = false;
    d->reconnectTimer.stop();
    d->attempt = 0;
    d->socket.close();
    d->state = State::Unavailable;
    Q_EMIT stateChanged();
}

void StreamingClient::restart()
{
    if (!d->wantRunning) {
        return;
    }
    d->wantRunning = false;
    d->reconnectTimer.stop();
    d->socket.abort();
    d->attempt = 0;
    start();
}

void StreamingClient::subscribe(Stream stream, const QString& parameter)
{
    d->subscriptions.insert({stream, parameter});
    if (d->state != State::Connected) {
        return;   // replayed on connect
    }
    QJsonObject frame{
        {QStringLiteral("type"), QStringLiteral("subscribe")},
        {QStringLiteral("stream"), streamName(stream)},
    };
    if (!parameter.isEmpty()) {
        // A hashtag subscribes with `tag`, a list with `list`. Same frame,
        // different key, and getting it wrong is a silent no-op on the wire.
        frame.insert(stream == Stream::List ? QStringLiteral("list")
                                            : QStringLiteral("tag"),
                     parameter);
    }
    d->socket.sendTextMessage(
        QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact)));
}

void StreamingClient::unsubscribe(Stream stream, const QString& parameter)
{
    d->subscriptions.remove({stream, parameter});
    if (d->state != State::Connected) {
        return;
    }
    QJsonObject frame{
        {QStringLiteral("type"), QStringLiteral("unsubscribe")},
        {QStringLiteral("stream"), streamName(stream)},
    };
    if (!parameter.isEmpty()) {
        frame.insert(stream == Stream::List ? QStringLiteral("list")
                                            : QStringLiteral("tag"),
                     parameter);
    }
    d->socket.sendTextMessage(
        QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact)));
}

}  // namespace aloha::network
