// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §4 — RFC 8252 loopback redirect.
//
// ASWebAuthenticationSession gave the Apple app a system-owned browser and a
// guaranteed callback. Neither exists here: embedding a web view would mean
// shipping a Chromium that would not carry the person's existing Nextcloud
// session, and custom URL schemes are unreliable on Linux. So the app listens
// on loopback and opens the person's own browser.

#include <QObject>
#include <QUrl>

#include <memory>

class QTcpServer;
class QTimer;

namespace aloha::network {

class LoopbackReceiver : public QObject {
    Q_OBJECT

public:
    /// Five fixed ports rather than an ephemeral one, because the
    /// authorisation server requires an exact redirect_uri match and the app
    /// row is registered once per host and cached.
    static constexpr quint16 kFirstPort = 41337;
    static constexpr quint16 kLastPort  = 41341;
    static constexpr int kTimeoutSeconds = 300;

    explicit LoopbackReceiver(QObject* parent = nullptr);
    ~LoopbackReceiver() override;

    /// Binds the first free port in the range, on 127.0.0.1 only — never
    /// QHostAddress::Any. Returns the redirect URI to register, or nothing
    /// when every port is taken, in which case the caller falls back to the
    /// custom scheme.
    [[nodiscard]] std::optional<QUrl> listen();

    [[nodiscard]] static QStringList candidateRedirectUris();
    [[nodiscard]] static QString customSchemeRedirectUri();

    void stop();

Q_SIGNALS:
    /// The full callback URL, with its code and state still to be validated.
    void redirectReceived(const QUrl& callback);
    void failed(const QString& reason);

private:
    void handleConnection();

    std::unique_ptr<QTcpServer> server_;
    std::unique_ptr<QTimer>     timeout_;
};

}  // namespace aloha::network
