// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/OAuthFlow.h"

#include "aloha/platform/CredentialStore.h"

#include <QDesktopServices>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QUrlQuery>

Q_LOGGING_CATEGORY(lcOAuth, "aloha.network.oauth")

namespace aloha::network {

QJsonObject ClientRegistration::toJson() const
{
    QJsonObject o;
    o[u"client_id"]     = clientId;
    o[u"client_secret"] = clientSecret;
    o[u"redirect_uri"]  = redirectUri;
    return o;
}

ClientRegistration ClientRegistration::fromJson(const QJsonObject& o)
{
    ClientRegistration r;
    r.clientId     = o.value(u"client_id").toString();
    r.clientSecret = o.value(u"client_secret").toString();
    r.redirectUri  = o.value(u"redirect_uri").toString();
    return r;
}

AuthorisationServer AuthorisationServer::defaultsFor(const QUrl& apiBase)
{
    AuthorisationServer s;
    s.authorizationEndpoint = apiBase.resolved(QUrl(QStringLiteral("oauth/authorize")));
    s.tokenEndpoint         = apiBase.resolved(QUrl(QStringLiteral("oauth/token")));
    s.revocationEndpoint    = apiBase.resolved(QUrl(QStringLiteral("oauth/revoke")));
    return s;
}

AuthorisationServer AuthorisationServer::fromMetadata(const QJsonObject& o,
                                                       const QUrl& apiBase)
{
    AuthorisationServer s = defaultsFor(apiBase);
    if (const QString v = o.value(u"authorization_endpoint").toString(); !v.isEmpty()) {
        s.authorizationEndpoint = QUrl(v);
    }
    if (const QString v = o.value(u"token_endpoint").toString(); !v.isEmpty()) {
        s.tokenEndpoint = QUrl(v);
    }
    if (const QString v = o.value(u"revocation_endpoint").toString(); !v.isEmpty()) {
        s.revocationEndpoint = QUrl(v);
    }
    return s;
}

OAuthFlow::OAuthFlow(ApiClient* client, QObject* parent)
    : QObject(parent), client_(client)
{
}

void OAuthFlow::cancel()
{
    if (receiver_ != nullptr) {
        receiver_->stop();
        receiver_->deleteLater();
        receiver_ = nullptr;
    }
    running_ = false;
}

void OAuthFlow::start(const QUrl& apiBase, const QString& instanceHost)
{
    if (running_) {
        return;
    }
    running_  = true;
    apiBase_  = apiBase;
    host_     = instanceHost;
    pkce_     = Pkce::generate();
    state_    = Pkce::generateState();

    // 03 §4 step 1 — use the server's published metadata where it has any.
    QUrl metadata = apiBase;
    metadata.setPath(QStringLiteral("/.well-known/oauth-authorization-server"));
    client_->get(metadata).then(this, [this, apiBase, instanceHost](
                                          const Result<Response>& r) {
        endpoints_ = r ? AuthorisationServer::fromMetadata(r->object(), apiBase)
                       : AuthorisationServer::defaultsFor(apiBase);
        registerClient(apiBase, instanceHost);
    });
}

void OAuthFlow::registerClient(const QUrl& apiBase, const QString& host)
{
    // The base is carried on the flow rather than passed through: it is
    // taken from apiBase_ below, and the parameter is kept so the signature
    // matches the step in 03 §4 it implements.
    Q_UNUSED(apiBase)
    auto& credentials = platform::CredentialStore::instance();

    // 03 §4 step 2 — the app row is cached per instance host and reused for
    // every subsequent account there. Nextcloud Social stores authorisations
    // in a table of their own, so one registered app holds many tokens.
    // G94 — an app registered with the admin scopes is a registration of
    // its own: a server refuses scopes its app row was not registered with.
    const QString cacheKey = scopes_ == QLatin1String(kScopes) ? host : host + QStringLiteral("#moderation");
    const auto cached = credentials.retrieve(
        QString::fromLatin1(platform::CredentialStore::kClientService), cacheKey);
    if (cached) {
        registration_ = ClientRegistration::fromJson(
            QJsonDocument::fromJson(cached->toUtf8()).object());
        if (registration_.isValid()) {
            authorise();
            return;
        }
    }

    // The loopback port is bound before registering, because the redirect URI
    // registered has to be the one actually listened on.
    receiver_ = new LoopbackReceiver(this);
    const auto bound = receiver_->listen();
    redirectUri_ = bound ? bound->toString()
                         : LoopbackReceiver::customSchemeRedirectUri();

    QStringList uris = LoopbackReceiver::candidateRedirectUris();
    if (!uris.contains(redirectUri_)) {
        uris.prepend(redirectUri_);
    }

    client_->send(Endpoint::oauth::registerApp(
                      QString::fromLatin1(kClientName), uris,
                      scopes_, QString::fromLatin1(kWebsite)))
        .then(this, [this, &credentials, cacheKey](const Result<Response>& r) {
            if (!r) {
                // 03 §4 — a 422 is the signal to retry with a single URI, for
                // a server that rejects the newline-separated list.
                if (r.error().httpStatus == 422) {
                    client_->send(Endpoint::oauth::registerApp(
                                      QString::fromLatin1(kClientName),
                                      {redirectUri_}, scopes_,
                                      QString::fromLatin1(kWebsite)))
                        .then(this, [this, &credentials, cacheKey](const Result<Response>& retry) {
                            if (!retry) {
                                running_ = false;
                                Q_EMIT failed(tr("That server refused to register "
                                                 "this app: %1")
                                                  .arg(retry.error().serverMessage));
                                return;
                            }
                            registration_ = ClientRegistration::fromJson(retry->object());
                            registration_.redirectUri = redirectUri_;
                            credentials.store(
                                QString::fromLatin1(platform::CredentialStore::kClientService),
                                cacheKey,
                                QString::fromUtf8(QJsonDocument(registration_.toJson())
                                                      .toJson(QJsonDocument::Compact)));
                            authorise();
                        });
                    return;
                }
                running_ = false;
                Q_EMIT failed(tr("That server refused to register this app: %1")
                                  .arg(r.error().serverMessage));
                return;
            }
            registration_ = ClientRegistration::fromJson(r->object());
            registration_.redirectUri = redirectUri_;
            if (!registration_.isValid()) {
                running_ = false;
                Q_EMIT failed(tr("That server's reply did not contain a client id."));
                return;
            }
            credentials.store(
                QString::fromLatin1(platform::CredentialStore::kClientService), cacheKey,
                QString::fromUtf8(
                    QJsonDocument(registration_.toJson()).toJson(QJsonDocument::Compact)));
            authorise();
        });
}

void OAuthFlow::authorise()
{
    if (receiver_ == nullptr) {
        receiver_ = new LoopbackReceiver(this);
        const auto bound = receiver_->listen();
        redirectUri_ = bound ? bound->toString()
                             : LoopbackReceiver::customSchemeRedirectUri();
        // Connected once, with the receiver: Qt::UniqueConnection cannot
        // tell two lambdas apart and asserts when asked to.
        connect(receiver_, &LoopbackReceiver::redirectReceived, this, &OAuthFlow::exchange);
        connect(receiver_, &LoopbackReceiver::failed, this, [this](const QString& why) {
            running_ = false;
            Q_EMIT failed(why);
        });
    }
    if (redirectUri_.isEmpty()) {
        redirectUri_ = registration_.redirectUri;
    }

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("client_id"), registration_.clientId);
    query.addQueryItem(QStringLiteral("redirect_uri"), redirectUri_);
    query.addQueryItem(QStringLiteral("scope"), scopes_);
    query.addQueryItem(QStringLiteral("state"), state_);
    query.addQueryItem(QStringLiteral("code_challenge"), pkce_.challenge);
    query.addQueryItem(QStringLiteral("code_challenge_method"), pkce_.method);

    QUrl authorize = endpoints_.authorizationEndpoint;
    authorize.setQuery(query);

    // 03 §4 step 3 — the system browser, not a private session: an existing
    // Nextcloud session there is the difference between one click and typing
    // a password.
    Q_EMIT browserOpened(authorize);
    QDesktopServices::openUrl(authorize);
}

void OAuthFlow::exchange(const QUrl& callback)
{
    const QUrlQuery query(callback);

    if (const QString error = query.queryItemValue(QStringLiteral("error"));
        !error.isEmpty()) {
        running_ = false;
        const QString description =
            query.queryItemValue(QStringLiteral("error_description"),
                                 QUrl::FullyDecoded);
        Q_EMIT failed(description.isEmpty() ? error : description);
        return;
    }

    // 03 §4 — compared in constant time; a mismatch aborts without an
    // exchange.
    if (!Pkce::constantTimeEquals(query.queryItemValue(QStringLiteral("state")),
                                  state_)) {
        running_ = false;
        Q_EMIT failed(tr("The sign-in reply did not match this request."));
        return;
    }
    const QString code = query.queryItemValue(QStringLiteral("code"));
    if (code.isEmpty()) {
        running_ = false;
        Q_EMIT failed(tr("The sign-in reply carried no code."));
        return;
    }

    QJsonObject form;
    form[u"grant_type"]    = QStringLiteral("authorization_code");
    form[u"code"]          = code;
    form[u"client_id"]     = registration_.clientId;
    form[u"client_secret"] = registration_.clientSecret;
    form[u"redirect_uri"]  = redirectUri_;
    form[u"code_verifier"] = pkce_.verifier;
    // 03 §4 — deliberately no `scope`: RFC 6749 §4.1.3 has none, and
    // Nextcloud Social refuses requests that send one against a stale app row.

    Endpoint endpoint = Endpoint::oauth::token(form);
    endpoint.path = endpoints_.tokenEndpoint.path().mid(1);

    client_->send(endpoint).then(this, [this](const Result<Response>& r) {
        if (!r) {
            running_ = false;
            // Never retried automatically: a code is spent in the same
            // statement that writes the token, so a second exchange fails.
            Q_EMIT failed(tr("The server would not exchange the sign-in code: %1")
                              .arg(r.error().serverMessage));
            return;
        }
        const QString token = r->object().value(u"access_token").toString();
        if (token.isEmpty()) {
            running_ = false;
            Q_EMIT failed(tr("The server returned no access token."));
            return;
        }
        // 03 §4 step 5 — verify, so the account entity is known before
        // anything is stored.
        client_->setAccessToken(token);
        client_->account(Endpoint::accounts::verifyCredentials())
            .then(this, [this, token](const Result<models::Account>& me) {
                running_ = false;
                if (!me) {
                    Q_EMIT failed(tr("Signed in, but the server would not say "
                                     "who you are: %1").arg(me.error().toString()));
                    return;
                }
                Q_EMIT succeeded(token, *me, registration_);
            });
    });
}

}  // namespace aloha::network
