// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §4 — authorisation-code grant with PKCE, through the person's own
// browser and back over a loopback redirect.

#include "aloha/network/ApiClient.h"
#include "aloha/network/LoopbackReceiver.h"
#include "aloha/network/Pkce.h"

#include <QObject>

namespace aloha::network {

struct ClientRegistration {
    QString clientId;
    QString clientSecret;
    QString redirectUri;

    [[nodiscard]] bool isValid() const
    {
        return !clientId.isEmpty() && !redirectUri.isEmpty();
    }
    [[nodiscard]] QJsonObject toJson() const;
    static ClientRegistration fromJson(const QJsonObject&);
};

struct AuthorisationServer {
    QUrl authorizationEndpoint;
    QUrl tokenEndpoint;
    QUrl revocationEndpoint;

    /// 03 §4 — falls back to {base}oauth/{authorize,token,revoke} and assumes
    /// S256 where the server publishes no metadata.
    static AuthorisationServer defaultsFor(const QUrl& apiBase);
    static AuthorisationServer fromMetadata(const QJsonObject&, const QUrl& apiBase);
};

class OAuthFlow : public QObject {
    Q_OBJECT

public:
    static constexpr auto kClientName = "Aloha Social";
    static constexpr auto kScopes     = "read write follow push";
    /// G94 — the same and the admin API, asked for only by "Allow moderation".
    static constexpr auto kModerationScopes = "read write follow push admin:read admin:write";
    void setScopes(const QString& scopes) { scopes_ = scopes; }
    [[nodiscard]] QString scopes() const { return scopes_; }
    static constexpr auto kWebsite    = "https://github.com/AlohaSocial/Desktop";

    explicit OAuthFlow(ApiClient* client, QObject* parent = nullptr);

    /// Registers the app if needed, opens the browser, waits for the
    /// redirect, exchanges the code, and verifies the token.
    ///
    /// With `signupPage`, the browser goes to that page of the same server
    /// first: Aloha Social takes the authorisation request along (its
    /// `return`) and comes back to it once the account exists.
    void start(const QUrl& apiBase, const QString& instanceHost, const QUrl& signupPage = {});
    void cancel();

    [[nodiscard]] bool isRunning() const { return running_; }

Q_SIGNALS:
    /// The URL the person's own browser was sent to. Surfaced so the UI can
    /// offer it as copyable text when the browser does not open.
    void browserOpened(const QUrl& authorizeUrl);
    /// The system has no browser to open it with, or refused to.
    void browserDidNotOpen();
    /// The person said no on the server's page.
    void declined();
    void succeeded(const QString& accessToken, const models::Account& account,
                   const ClientRegistration&);
    void failed(const QString& message);

private:
    [[nodiscard]] bool listen();
    void closeReceiver();
    void fail(const QString& message);
    [[nodiscard]] QString registrationKey() const;
    void useCachedRegistration();
    void registerClient(bool singleUri = false);
    void authorise();
    void exchange(const QUrl& callback);

    ApiClient* client_ = nullptr;
    LoopbackReceiver* receiver_ = nullptr;

    QUrl apiBase_;
    QUrl signupPage_;
    QString host_;
    AuthorisationServer endpoints_;
    ClientRegistration registration_;
    Pkce pkce_;
    QString state_;
    QString redirectUri_;
    bool running_ = false;
    /// Answers to an attempt that was cancelled are dropped.
    int attempt_ = 0;
    QString scopes_ = QString::fromLatin1(kScopes);
};

}  // namespace aloha::network
