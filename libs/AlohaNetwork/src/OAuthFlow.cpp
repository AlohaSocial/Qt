// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/OAuthFlow.h"

#include "aloha/network/NetworkManager.h"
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
    // Taken only on the server's own secure origin. The code, the client
    // secret and the token go to these addresses, and the first is opened in
    // the browser: a reply must not be able to point them anywhere else.
    const auto take = [&o, &apiBase](QLatin1StringView key, QUrl& into) {
        const QUrl url(o.value(key).toString());
        if (url.isValid() && isSameOrigin(url, apiBase)) {
            into = url;
        }
    };
    take(QLatin1StringView("authorization_endpoint"), s.authorizationEndpoint);
    take(QLatin1StringView("token_endpoint"), s.tokenEndpoint);
    take(QLatin1StringView("revocation_endpoint"), s.revocationEndpoint);
    return s;
}

OAuthFlow::OAuthFlow(ApiClient* client, QObject* parent)
    : QObject(parent), client_(client)
{
}

void OAuthFlow::cancel()
{
    closeReceiver();
    // Whatever is still under way belongs to the attempt given up.
    ++attempt_;
    running_ = false;
}

void OAuthFlow::closeReceiver()
{
    if (receiver_ != nullptr) {
        receiver_->disconnect(this);
        receiver_->stop();
        receiver_->deleteLater();
        receiver_ = nullptr;
    }
}

void OAuthFlow::fail(const QString& message)
{
    closeReceiver();
    ++attempt_;
    running_ = false;
    Q_EMIT failed(message);
}

bool OAuthFlow::listen()
{
    // Made anew for every attempt, and connected here, in the one place it
    // is made: a receiver from an earlier attempt has stopped listening, and
    // one nobody is connected to takes the browser's answer and drops it.
    closeReceiver();
    receiver_ = new LoopbackReceiver(this);
    connect(receiver_, &LoopbackReceiver::redirectReceived, this, &OAuthFlow::exchange);
    connect(receiver_, &LoopbackReceiver::failed, this, &OAuthFlow::fail);
    const auto bound = receiver_->listen();
    if (!bound) {
        fail(tr("The browser's answer could not be received: every local port Aloha Social "
                "may use is taken by other programs."));
        return false;
    }
    redirectUri_ = bound->toString();
    return true;
}

void OAuthFlow::start(const QUrl& apiBase, const QString& instanceHost, const QUrl& signupPage)
{
    if (running_) {
        return;
    }
    running_  = true;
    apiBase_  = apiBase;
    // The request names this sign-in: it goes to the server's own pages only.
    signupPage_ = isSameOrigin(signupPage, apiBase) ? signupPage : QUrl();
    host_     = instanceHost;
    pkce_     = Pkce::generate();
    state_    = Pkce::generateState();
    registration_ = {};
    const int attempt = ++attempt_;

    // This server, as nobody: the client may still hold what an earlier
    // sign-in left, and another server must never see that token.
    client_->setApiBase(apiBase);
    client_->setAccessToken({});

    // The loopback port is bound before registering, because the redirect URI
    // registered has to be the one actually listened on.
    if (!listen()) {
        return;
    }

    // 03 §4 step 1 — use the server's published metadata where it has any.
    QUrl metadata = apiBase;
    metadata.setPath(QStringLiteral("/.well-known/oauth-authorization-server"));
    client_->get(metadata).then(this, [this, attempt, apiBase](const Result<Response>& r) {
        if (attempt != attempt_) {
            return;
        }
        endpoints_ = r ? AuthorisationServer::fromMetadata(r->object(), apiBase)
                       : AuthorisationServer::defaultsFor(apiBase);
        useCachedRegistration();
    });
}

QString OAuthFlow::registrationKey() const
{
    // G94 — an app registered with the admin scopes is a registration of
    // its own: a server refuses scopes its app row was not registered with.
    return scopes_ == QLatin1String(kScopes) ? host_ : host_ + QStringLiteral("#moderation");
}

void OAuthFlow::useCachedRegistration()
{
    // 03 §4 step 2 — the app row is cached per instance host and reused for
    // every subsequent account there. Nextcloud Social stores authorisations
    // in a table of their own, so one registered app holds many tokens.
    const auto cached = platform::CredentialStore::instance().retrieve(
        QString::fromLatin1(platform::CredentialStore::kClientService), registrationKey());
    if (cached) {
        registration_ = ClientRegistration::fromJson(
            QJsonDocument::fromJson(cached->toUtf8()).object());
    }
    if (!registration_.isValid()) {
        registerClient();
        return;
    }
    // A server forgets apps (Mastodon clears unused ones, a Nextcloud is set
    // up again), and then its sign-in page only says "unknown client". Asked
    // first; anything but that very answer keeps the registration.
    Endpoint probe = Endpoint::oauth::token(QJsonObject{
        {QStringLiteral("grant_type"), QStringLiteral("client_credentials")},
        {QStringLiteral("client_id"), registration_.clientId},
        {QStringLiteral("client_secret"), registration_.clientSecret}});
    probe.path = endpoints_.tokenEndpoint.path();
    const int attempt = attempt_;
    client_->send(probe).then(this, [this, attempt](const Result<Response>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r && (r.error().httpStatus == 400 || r.error().httpStatus == 401)
            && r.error().serverMessage.contains(QLatin1String("invalid_client"))) {
            registerClient();
            return;
        }
        authorise();
    });
}

void OAuthFlow::registerClient(bool singleUri)
{
    QStringList uris{redirectUri_};
    if (!singleUri) {
        uris = LoopbackReceiver::candidateRedirectUris();
    }
    const int attempt = attempt_;
    client_->send(Endpoint::oauth::registerApp(QString::fromLatin1(kClientName), uris, scopes_,
                                               QString::fromLatin1(kWebsite)))
        .then(this, [this, attempt, singleUri](const Result<Response>& r) {
            if (attempt != attempt_) {
                return;
            }
            if (!r) {
                // 03 §4 — a 422 is the signal to retry with a single URI, for
                // a server that rejects the newline-separated list.
                if (r.error().httpStatus == 422 && !singleUri) {
                    registerClient(true);
                    return;
                }
                fail(tr("That server refused to register this app: %1")
                         .arg(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage));
                return;
            }
            registration_ = ClientRegistration::fromJson(r->object());
            registration_.redirectUri = redirectUri_;
            if (!registration_.isValid()) {
                fail(tr("That server's reply did not contain a client id."));
                return;
            }
            // A registration good for one port only is not kept: the next
            // sign-in may have to listen on another.
            if (!singleUri) {
                platform::CredentialStore::instance().store(
                    QString::fromLatin1(platform::CredentialStore::kClientService),
                    registrationKey(),
                    QString::fromUtf8(
                        QJsonDocument(registration_.toJson()).toJson(QJsonDocument::Compact)));
            }
            authorise();
        });
}

void OAuthFlow::authorise()
{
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
    if (!signupPage_.isEmpty()) {
        QUrlQuery signup(signupPage_);
        signup.addQueryItem(QStringLiteral("return"),
                            QString::fromLatin1(QUrl::toPercentEncoding(
                                authorize.toString(QUrl::FullyEncoded))));
        authorize = signupPage_;
        authorize.setQuery(signup);
    }

    // 03 §4 step 3 — the system browser, not a private session: an existing
    // Nextcloud session there is the difference between one click and typing
    // a password.
    Q_EMIT browserOpened(authorize);
    if (!QDesktopServices::openUrl(authorize)) {
        Q_EMIT browserDidNotOpen();
    }
}

void OAuthFlow::exchange(const QUrl& callback)
{
    closeReceiver();
    const QUrlQuery query(callback);

    if (const QString error = query.queryItemValue(QStringLiteral("error"));
        !error.isEmpty()) {
        if (error == QLatin1String("access_denied")) {
            cancel();
            Q_EMIT declined();
            return;
        }
        const QString description =
            query.queryItemValue(QStringLiteral("error_description"),
                                 QUrl::FullyDecoded);
        fail(description.isEmpty() ? error : description);
        return;
    }

    // 03 §4 — compared in constant time; a mismatch aborts without an
    // exchange.
    if (!Pkce::constantTimeEquals(query.queryItemValue(QStringLiteral("state")),
                                  state_)) {
        fail(tr("The sign-in reply did not match this request."));
        return;
    }
    const QString code = query.queryItemValue(QStringLiteral("code"));
    if (code.isEmpty()) {
        fail(tr("The sign-in reply carried no code."));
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
    // Absolute on the server, slash and all: the base may have a path of its
    // own (/index.php/apps/social/), which this address already includes.
    endpoint.path = endpoints_.tokenEndpoint.path();

    const int attempt = attempt_;
    client_->send(endpoint).then(this, [this, attempt](const Result<Response>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r) {
            // Never retried automatically: a code is spent in the same
            // statement that writes the token, so a second exchange fails.
            fail(tr("The server would not exchange the sign-in code: %1")
                              .arg(r.error().serverMessage));
            return;
        }
        const QString token = r->object().value(u"access_token").toString();
        if (token.isEmpty()) {
            fail(tr("The server returned no access token."));
            return;
        }
        // 03 §4 step 5 — verify, so the account entity is known before
        // anything is stored.
        client_->setAccessToken(token);
        client_->account(Endpoint::accounts::verifyCredentials())
            .then(this, [this, attempt, token](const Result<models::Account>& me) {
                // The token has gone into the account; this client keeps none.
                client_->setAccessToken({});
                if (attempt != attempt_) {
                    return;
                }
                if (!me) {
                    fail(tr("Signed in, but the server would not say "
                                     "who you are: %1").arg(me.error().toString()));
                    return;
                }
                running_ = false;
                Q_EMIT succeeded(token, *me, registration_);
            });
    });
}

}  // namespace aloha::network
