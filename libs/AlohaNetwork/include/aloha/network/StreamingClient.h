// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §2 — where a server offers streaming, the desktop holds a WebSocket open
// and polling runs underneath as a safety net. Nextcloud Social does not offer
// it: InstanceService returns an empty `urls` object precisely so a client
// falls back immediately rather than after a timeout. So the contract here is
// not "connect" but "say clearly whether streaming is available, and never
// let its absence stop the polling that is doing the actual work".
//
// That is why `unavailable()` is a first-class state alongside `connected()`,
// and why the poller is never suspended until a subscription is confirmed.

#include <QObject>
#include <QString>
#include <QUrl>

#include <chrono>
#include <memory>

namespace aloha::models {
struct ServerCapabilities;
}

namespace aloha::network {

class StreamingClient : public QObject {
    Q_OBJECT

public:
    enum class State {
        /// No streaming URL was advertised, or the health probe failed. This
        /// is the expected state against Nextcloud Social and is not an error.
        Unavailable,
        Connecting,
        Connected,
        /// Connected once and dropped; a reconnect is scheduled.
        Reconnecting,
    };
    Q_ENUM(State)

    /// 08 §2 — the four streams the desktop subscribes to. A list timeline
    /// subscribes with a parameter, so it is not in the enum.
    enum class Stream { User, UserNotification, Public, PublicLocal, Hashtag, List };
    Q_ENUM(Stream)

    explicit StreamingClient(QObject* parent = nullptr);
    ~StreamingClient() override;

    /// Reads instance.urls.streaming_api. An absent or empty URL leaves the
    /// client Unavailable and nothing further happens — no request, no timer,
    /// no log line per minute.
    void configure(const models::ServerCapabilities&, const QString& accessToken,
                   const QUrl& apiBase);
    /// Whether the account's token may go to `streaming`: the API's own host
    /// or one under the same domain, and never unencrypted where the API is
    /// not. The address comes from the server's instance document.
    [[nodiscard]] static bool mayStreamFrom(const QUrl& streaming, const QUrl& apiBase);

    [[nodiscard]] State state() const;
    [[nodiscard]] bool connected() const { return state() == State::Connected; }
    /// True when this server has no streaming to offer. The UI says "updates
    /// every 90 seconds" rather than showing a broken live indicator.
    [[nodiscard]] bool unavailable() const { return state() == State::Unavailable; }
    [[nodiscard]] QString stateText() const;

    void start();
    void stop();
    /// Drops the connection and opens a new one at once. After the computer
    /// slept the old one is dead without anybody having said so.
    void restart();

    void subscribe(Stream, const QString& parameter = {});
    void unsubscribe(Stream, const QString& parameter = {});

    /// Exposed for tests: the backoff schedule, which must be capped so a
    /// server that is down does not get hammered by every open client.
    [[nodiscard]] static std::chrono::milliseconds backoffFor(int attempt);
    /// The wire name a stream subscribes under.
    [[nodiscard]] static QString streamName(Stream);

Q_SIGNALS:
    void stateChanged();
    /// A `update` event on a subscribed stream: one status, already decoded
    /// by the caller from this raw payload.
    void statusReceived(const QString& stream, const QByteArray& payload);
    /// An edited post, as it now is (`status.update`).
    void statusUpdated(const QString& stream, const QByteArray& payload);
    void statusDeleted(const QString& stream, const QString& statusId);
    void notificationReceived(const QByteArray& payload);
    /// Anything else the server sends. Kept as a signal rather than dropped
    /// so an unknown event is visible in a log rather than invisible.
    void unhandledEvent(const QString& event);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

}  // namespace aloha::network
