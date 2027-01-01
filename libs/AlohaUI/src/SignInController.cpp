// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SignInController.h"

#include "aloha/network/NetworkManager.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QVariantMap>

namespace aloha::ui {

using network::ServerProbe;

Q_LOGGING_CATEGORY(lcSignIn, "aloha.ui.signin")

SignInController::SignInController(QNetworkAccessManager* network, QObject* parent)
    : QObject(parent)
{
    client_ = new network::ApiClient(this);
    if (network != nullptr) {
        client_->setNetworkAccessManager(network);
    }
    probe_ = new ServerProbe(client_->networkAccessManager(), this);
    oauth_ = new network::OAuthFlow(client_, this);

    connect(oauth_, &network::OAuthFlow::failed, this,
            [this](const QString& why) { fail(why, {}, false); });
    // "No" on the server's page is a change of mind, not a failure.
    connect(oauth_, &network::OAuthFlow::declined, this, &SignInController::cancel);
    connect(oauth_, &network::OAuthFlow::browserOpened, this, [this](const QUrl& url) {
        approvalUrl_ = url;
        Q_EMIT changed();
    });
    connect(oauth_, &network::OAuthFlow::browserDidNotOpen, this, [this] {
        browserDidNotOpen_ = true;
        Q_EMIT changed();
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

QString SignInController::serverTitle() const
{
    return instance_.title.isEmpty() ? instance_.domain : instance_.title;
}

void SignInController::setPhase(Phase phase)
{
    phase_ = phase;
    Q_EMIT changed();
}

void SignInController::fail(const QString& message, const QStringList& attempted, bool snippet)
{
    // What was tried is for whoever runs the server, not for the screen: the
    // log keeps it, the screen keeps one line.
    qCInfo(lcSignIn) << "sign-in stopped:" << message << attempted;
    error_ = message;
    attempted_ = attempted;
    offersSnippet_ = snippet;
    approvalUrl_.clear();
    browserDidNotOpen_ = false;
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
    knownBase_.clear();
    reset();
    askForModeration(false);
    purpose_ = purpose == QLatin1String("add") ? purpose : QStringLiteral("first");
    againHandle_.clear();
    Q_EMIT changed();
    Q_EMIT started({});
}

void SignInController::beginAt(const QString& purpose, const QString& handle,
                               const QUrl& apiBase)
{
    knownBase_ = apiBase;
    askForModeration(false);
    purpose_ = purpose;
    againHandle_ = handle;
    Q_EMIT started(address());
    resume(Then::Authorise);
}

void SignInController::resume(Then then)
{
    reset();
    setPhase(Phase::Probing);
    const int attempt = attempt_;
    const QUrl apiBase = knownBase_;
    client_->setApiBase(apiBase);
    client_->setAccessToken({});
    client_->instance().then(this, [this, attempt, apiBase, then](
                                       const network::Result<models::Instance>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (r) {
            adopt(apiBase, *r, then);
            return;
        }
        // The server moved: discovery from the host, as if it were typed.
        discover(apiBase.host(), then);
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
    error_.clear();
    attempted_.clear();
    offersSnippet_ = false;
    approvalUrl_.clear();
    browserDidNotOpen_ = false;
    creatingAccount_ = false;
    setPhase(Phase::Idle);
}

void SignInController::cancel()
{
    reset();
}

void SignInController::connectTo(const QString& typed)
{
    if (working()) {
        return;
    }
    if (!knownBase_.isEmpty() && typed.trimmed() == knownBase_.host()) {
        resume(Then::Authorise);
        return;
    }
    discover(typed, Then::Authorise);
}

void SignInController::lookAt(const QString& typed)
{
    if (!working()) {
        discover(typed, Then::Look);
    }
}

void SignInController::createAccountAt(const QString& domain)
{
    if (!working()) {
        discover(domain, Then::CreateAccount);
    }
}

void SignInController::probe(const QString& typed)
{
    discover(typed, Then::Stop);
}

void SignInController::discover(const QString& typed, Then then)
{
    if (!isValidAddress(typed)) {
        fail(tr("That doesn't look like a server address."), {}, false);
        return;
    }
    reset();
    const int attempt = attempt_;
    setPhase(Phase::Probing);

    probe_->discover(typed).then(this, [this, attempt, typed, then](
                                           const network::Result<ServerProbe::Outcome>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r) {
            QStringList tried;
            for (const QUrl& c : ServerProbe::candidatesFor(typed)) {
                tried.append(c.toString());
            }
            fail(tr("Could not find Aloha Social or a Mastodon-compatible API at that address."), tried, true);
            return;
        }
        attempted_ = r->attempted;
        adopt(r->apiBase, r->instance, then);
    });
}

void SignInController::useManualBase(const QString& base)
{
    if (phase_ == Phase::Probing || phase_ == Phase::Authorising) {
        return;
    }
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
    reset();
    const int attempt = attempt_;
    setPhase(Phase::Probing);
    client_->setApiBase(url);
    client_->setAccessToken({});
    client_->instance().then(this, [this, attempt, url](
                                       const network::Result<models::Instance>& r) {
        if (attempt != attempt_) {
            return;
        }
        if (!r) {
            fail(tr("Nothing answered at that address."), {url.toString()}, true);
            return;
        }
        adopt(url, *r, Then::Authorise);
    });
}

void SignInController::adopt(const QUrl& apiBase, const models::Instance& instance, Then then)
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
    // The capabilities go with the account; waiting for them costs a moment
    // and spares a half-configured account.
    probe_->detectCapabilities(apiBase, instance)
        .then(this, [this, attempt, apiBase, instance, then](
                        const network::Result<models::ServerCapabilities>& caps) {
            if (attempt != attempt_) {
                return;
            }
            capabilities_ = caps ? *caps
                                 : models::ServerCapabilities::fromInstance(instance, apiBase);
            setPhase(Phase::Found);
            if (then == Then::Authorise) {
                authorise();
            } else if (then == Then::CreateAccount) {
                if (!instance_.registrationsEnabled || instance_.registrationUrl.isEmpty()
                    || !network::isSameOrigin(instance_.registrationUrl, apiBase_)) {
                    fail(tr("%1 is not taking new people right now.").arg(serverTitle()), {}, false);
                    return;
                }
                authorise(instance_.registrationUrl);
            } else if (then == Then::Look) {
                Q_EMIT readyToLook();
            }
        });
}

void SignInController::authorise(const QUrl& signupPage)
{
    if (apiBase_.isEmpty() || phase_ == Phase::Authorising) {
        return;
    }
    error_.clear();
    approvalUrl_.clear();
    browserDidNotOpen_ = false;
    creatingAccount_ = !signupPage.isEmpty();
    setPhase(Phase::Authorising);
    oauth_->start(apiBase_, apiBase_.host(), signupPage);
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

void SignInController::copyApprovalLink()
{
    if (auto* clipboard = QGuiApplication::clipboard(); clipboard != nullptr && !approvalUrl_.isEmpty()) {
        clipboard->setText(approvalUrl());
    }
}

}  // namespace aloha::ui
