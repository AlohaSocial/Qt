// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SignInController.h"

#include "aloha/html/Parser.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QVariantMap>

namespace aloha::ui {

using network::ServerProbe;

SignInController::SignInController(QNetworkAccessManager* network, QObject* parent)
    : QObject(parent)
{
    client_ = new network::ApiClient(this);
    if (network != nullptr) {
        client_->setNetworkAccessManager(network);
    }
    probe_ = new ServerProbe(client_->networkAccessManager(), this);
    oauth_ = new network::OAuthFlow(client_, this);

    connect(oauth_, &network::OAuthFlow::failed, this, [this](const QString& why) {
        // Back to the card: the server is still the right one, and "Sign in"
        // tries again.
        error_ = why;
        setPhase(Phase::Found);
    });
    connect(oauth_, &network::OAuthFlow::succeeded, this,
            [this](const QString& token, const models::Account& me,
                   const network::ClientRegistration& registration) {
                finish(token, me, registration);
            });
}

bool SignInController::isValidAddress(const QString& typed)
{
    return !ServerProbe::normaliseInput(typed).isEmpty();
}

QString SignInController::serverSnippet()
{
    // 03 §2 — the rules from Nextcloud Social's own documentation, as the
    // Apple app copies them: an internal proxy, not a redirect, because a
    // redirect loses the Authorization header.
    return QStringLiteral(
        "# Apache — serve the Mastodon client API at the domain root.\n"
        "# Internal proxy, not a redirect: a redirect loses the Authorization\n"
        "# header that clients drop when following one.\n"
        "RewriteEngine On\n"
        "RewriteRule ^/?api/(.*)$   /index.php/apps/social/api/$1   [PT,L,QSA]\n"
        "RewriteRule ^/?oauth/(.*)$ /index.php/apps/social/oauth/$1 [PT,L,QSA]\n"
        "\n"
        "# nginx\n"
        "location ^~ /api/   { rewrite ^/api/(.*)$   /index.php/apps/social/api/$1   last; }\n"
        "location ^~ /oauth/ { rewrite ^/oauth/(.*)$ /index.php/apps/social/oauth/$1 last; }\n");
}

QString SignInController::explain(const QUrl& candidate, const QString& typed)
{
    const QString path = candidate.path();
    const QString normalised = ServerProbe::normaliseInput(typed);
    const QString hint = normalised.contains(u'/') ? normalised.section(u'/', 1) : QString();
    if (path == QLatin1String("/")) {
        return tr("the domain root");
    }
    if (path == QLatin1String("/index.php/apps/social/")) {
        return tr("Nextcloud Social, without the rewrite rules");
    }
    if (path == QLatin1String("/apps/social/")) {
        return tr("Nextcloud Social with pretty URLs, without the rewrite rules");
    }
    if (!hint.isEmpty() && path == u'/' + hint + QStringLiteral("/index.php/apps/social/")) {
        return tr("Nextcloud Social in a subdirectory");
    }
    if (!hint.isEmpty() && path == u'/' + hint + u'/') {
        return tr("the address you typed");
    }
    return tr("the API address you entered");
}

QString SignInController::serverTitle() const
{
    return instance_.title.isEmpty() ? instance_.domain : instance_.title;
}

QString SignInController::serverDescription() const
{
    // The description is HTML on Mastodon; the card shows its words.
    const QString text = instance_.shortDescription.isEmpty() ? instance_.description
                                                              : instance_.shortDescription;
    return html::Parser::plainText(text).trimmed();
}

QString SignInController::thumbnailUrl() const
{
    return instance_.thumbnail ? instance_.thumbnail->toString() : QString();
}

QString SignInController::serverFacts() const
{
    QStringList parts;
    if (instance_.userCount > 0) {
        parts.append(tr("%Ln people", nullptr, instance_.userCount));
    }
    if (instance_.registrationsEnabled) {
        parts.append(instance_.approvalRequired ? tr("Registrations open, approval required")
                                                : tr("Registrations open"));
    }
    return parts.join(QStringLiteral(" · "));
}

QString SignInController::createAccountUrl() const
{
    if (instance_.domain.isEmpty()) {
        return {};
    }
    return QStringLiteral("https://%1/").arg(instance_.domain);
}

void SignInController::setPhase(Phase phase)
{
    phase_ = phase;
    Q_EMIT changed();
}

void SignInController::fail(const QString& message, const QStringList& attempted, bool snippet)
{
    error_ = message;
    attempted_ = attempted;
    offersSnippet_ = snippet;
    candidate_.clear();
    setPhase(Phase::Failed);
}

void SignInController::askForModeration(bool on)
{
    if (oauth_ != nullptr) {
        oauth_->setScopes(QString::fromLatin1(on ? network::OAuthFlow::kModerationScopes
                                                 : network::OAuthFlow::kScopes));
    }
}

void SignInController::begin(const QString& purpose)
{
    reset();
    askForModeration(false);
    purpose_ = purpose == QLatin1String("add") ? purpose : QStringLiteral("first");
    againHandle_.clear();
    Q_EMIT changed();
}

void SignInController::beginAt(const QString& purpose, const QString& handle,
                               const QUrl& apiBase)
{
    reset();
    askForModeration(false);
    purpose_ = purpose;
    againHandle_ = handle;
    typed_ = apiBase.host();
    candidate_ = apiBase.toString();
    setPhase(Phase::Probing);
    const int attempt = attempt_;
    client_->setApiBase(apiBase);
    client_->setAccessToken({});
    client_->instance().then(this, [this, attempt, apiBase](
                                       const network::Result<models::Instance>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (r) {
            adopt(apiBase, *r, apiBase.host(), true);
            return;
        }
        // The server moved: discovery from the host, as if it were typed.
        probe(apiBase.host());
    });
}

void SignInController::reset()
{
    ++attempt_;
    oauth_->cancel();
    apiBase_.clear();
    instance_ = {};
    capabilities_ = {};
    rules_.clear();
    foundAt_.clear();
    error_.clear();
    attempted_.clear();
    offersSnippet_ = false;
    candidate_.clear();
    setPhase(Phase::Idle);
}

void SignInController::cancel()
{
    reset();
}

void SignInController::probe(const QString& typed)
{
    if (!isValidAddress(typed)) {
        fail(tr("That doesn't look like a server address. Try cloud.example.com or "
                "@you@cloud.example.com."),
             {}, false);
        return;
    }
    ++attempt_;
    const int attempt = attempt_;
    typed_ = typed;
    error_.clear();
    attempted_.clear();
    const QList<QUrl> candidates = ServerProbe::candidatesFor(typed);
    candidate_ = candidates.isEmpty() ? QString() : candidates.first().toString();
    setPhase(Phase::Probing);

    probe_->discover(typed).then(this, [this, attempt, typed, candidates](
                                           const network::Result<ServerProbe::Outcome>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r) {
            QStringList tried;
            for (const QUrl& c : candidates) {
                tried.append(c.toString());
            }
            fail(tr("Couldn't find a Mastodon API at that address. If this is a Nextcloud, "
                    "its administrator may still need to apply the web-server rules."),
                 tried, true);
            return;
        }
        attempted_ = r->attempted;
        adopt(r->apiBase, r->instance, typed, false);
    });
}

void SignInController::useManualBase(const QString& base)
{
    QString text = base.trimmed();
    if (!text.contains(QLatin1String("://"))) {
        text.prepend(QStringLiteral("https://"));
    }
    if (!text.endsWith(u'/')) {
        text.append(u'/');
    }
    const QUrl url(text);
    if (!url.isValid() || url.host().isEmpty() || url.scheme() != QLatin1String("https")) {
        fail(tr("That address couldn't be understood."), attempted_, offersSnippet_);
        return;
    }
    ++attempt_;
    const int attempt = attempt_;
    candidate_ = url.toString();
    setPhase(Phase::Probing);
    client_->setApiBase(url);
    client_->setAccessToken({});
    client_->instance().then(this, [this, attempt, url](
                                       const network::Result<models::Instance>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r) {
            fail(tr("No Mastodon API answered at that address."), {url.toString()}, true);
            return;
        }
        adopt(url, *r, QString(), false);
    });
}

void SignInController::adopt(const QUrl& apiBase, const models::Instance& instance,
                             const QString& typed, bool authoriseWhenReady)
{
    const int attempt = attempt_;
    apiBase_ = apiBase;
    instance_ = instance;
    rules_.clear();
    for (const models::InstanceRule& rule : instance.rules) {
        rules_.append(QVariantMap{{QStringLiteral("id"), rule.id},
                                  {QStringLiteral("text"), rule.text},
                                  {QStringLiteral("hint"), rule.hint}});
    }
    const QString explanation =
        typed.isEmpty() ? tr("the API address you entered") : explain(apiBase, typed);
    foundAt_ = apiBase.path() == QLatin1String("/")
                   ? QString()
                   : tr("Found at %1.").arg(explanation);
    candidate_.clear();
    // The capabilities go with the account; the card waits for them, which
    // costs a moment and spares a half-configured account.
    probe_->detectCapabilities(apiBase, instance)
        .then(this, [this, attempt, apiBase, instance, authoriseWhenReady](
                        const network::Result<models::ServerCapabilities>& caps) {
            if (attempt != attempt_) {
                return;
            }
            capabilities_ = caps ? *caps
                                 : models::ServerCapabilities::fromInstance(instance, apiBase);
            setPhase(Phase::Found);
            if (authoriseWhenReady) {
                authorise();
            }
        });
}

void SignInController::authorise()
{
    if (apiBase_.isEmpty() || phase_ == Phase::Authorising) {
        return;
    }
    error_.clear();
    setPhase(Phase::Authorising);
    oauth_->start(apiBase_, apiBase_.host());
}

void SignInController::finish(const QString& token, const models::Account& me,
                              const network::ClientRegistration& registration)
{
    SignInResult result;
    result.registration = registration;
    result.token = token;
    result.account = me;
    result.apiBase = apiBase_;
    result.capabilities = capabilities_;
    result.rules = rules_;
    result.serverTitle = serverTitle();
    reset();
    Q_EMIT succeeded(result);
}

void SignInController::copyServerSnippet()
{
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(serverSnippet());
    }
    Q_EMIT snippetCopied();
}

}  // namespace aloha::ui
