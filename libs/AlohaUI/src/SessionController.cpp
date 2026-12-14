// SPDX-License-Identifier: MIT
#include "aloha/ui/SessionController.h"

#include "aloha/design/DesignTokens.h"
#include "aloha/html/Parser.h"
#include "aloha/models/ComposerText.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/ui/LinkRouter.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSettings>
#include <QLocale>
#include <QVariantMap>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

Q_LOGGING_CATEGORY(lcSession, "aloha.ui.session")

namespace aloha::ui {

using network::ApiClient;
using network::Endpoint;
using network::ServerProbe;

SessionController::SessionController(TimelineModel* model, ThreadModel* thread,
                                     ComposerController* composer,
                                     NotificationModel* notifications,
                                     design::DesignTokens* tokens,
                                     QNetworkAccessManager* network,
                                     QObject* parent)
    : QObject(parent), model_(model), thread_(thread), composer_(composer),
      notifications_(notifications), tokens_(tokens),
      openExternal_([](const QUrl& url) { QDesktopServices::openUrl(url); })
{
    db_ = std::make_unique<store::Database>(store::Database::defaultFilePath());
    QString error;
    storeAvailable_ = db_->open(&error);
    if (!storeAvailable_) {
        // 01 §6 — offline and degraded are first-class states, not errors.
        // Without a cache the timeline still works; it just does not survive
        // a restart, and nothing silently does nothing.
        qCWarning(lcSession) << "store unavailable:" << error;
        storeError_ = error;
    } else {
        repo_ = std::make_unique<store::TimelineRepository>(*db_);
        accounts_ = std::make_unique<store::AccountRepository>(*db_);
        // The cache is account-scoped, and this unauthenticated session uses
        // a fixed pseudo-account so its rows are separable from a real one's.
        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral(
            "INSERT INTO account (id, instance_host, api_base, handle, added_at) "
            "VALUES (?,?,?,?,?) ON CONFLICT(id) DO NOTHING"));
        q.addBindValue(accountId_);
        q.addBindValue(QStringLiteral(""));
        q.addBindValue(QStringLiteral(""));
        q.addBindValue(QStringLiteral("public"));
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
        q.exec();
    }
    client_ = new ApiClient(this);
    if (network != nullptr) {
        client_->setNetworkAccessManager(network);
    }
    probe_  = new ServerProbe(client_->networkAccessManager(), this);
    oauth_  = new network::OAuthFlow(client_, this);
    uploader_ = new network::MediaUploader(client_, this);
    streaming_ = new network::StreamingClient(this);
    translation_ = new intelligence::ServerTranslationService(client_, this);
    settings_ = new SettingsController(tokens_, this);
    breakReminder_ = new BreakReminderClock(this);
    settings_->setStreamingClient(streaming_);
    settings_->setTranslationService(translation_);

    connect(streaming_, &network::StreamingClient::stateChanged, this,
            &SessionController::syncChanged);
    // 08 §2 — streaming does not replace polling, it sits on top of it. The
    // timer runs whether or not the socket is up, because a dropped socket
    // that nobody noticed is indistinguishable from a quiet timeline.
    pollTimer_.setSingleShot(false);
    connect(&pollTimer_, &QTimer::timeout, this, [this] {
        if (state_ == State::Connected) {
            fetch(true);
            refreshNotifications();
        }
    });
    connect(settings_, &SettingsController::syncChanged, this, [this] {
        if (pollTimer_.isActive()) {
            pollTimer_.setInterval(settings_->pollIntervalSeconds() * 1000);
        }
        Q_EMIT syncChanged();
    });

    // A status arriving over the socket is merged exactly as a polled one is,
    // so there is one path into the store and one set of gap rules.
    connect(streaming_, &network::StreamingClient::statusReceived, this,
            [this](const QString&, const QByteArray& payload) {
                auto status = models::Status::fromJson(
                    QJsonDocument::fromJson(payload).object());
                if (!status || !repo_) {
                    return;
                }
                repo_->merge(accountId_, timelineKey_, {*status}, true, false);
                loadFromCache();
            });
    connect(streaming_, &network::StreamingClient::notificationReceived, this,
            [this](const QByteArray&) { refreshNotifications(); });

    connect(translation_, &intelligence::TranslationService::translated, this,
            [this](const QString& statusId, const intelligence::Translation& t) {
                // 10 §4 — attributed, always. A person should know where
                // their words went even when there is only one answer. The
                // body is replaced in whichever lists show the post.
                const QString attribution = tr("Translated by %1").arg(t.providerName);
                for (TimelineModel* m : timelineModels()) {
                    m->setTranslation(statusId, t.content, attribution);
                }
                Q_EMIT statusTranslated(statusId, t.content, attribution);
            });
    connect(translation_, &intelligence::TranslationService::failed, this,
            &SessionController::translationFailed);

    // 03 §5 — a 401 on any call may mean the sign-in has expired.
    connect(client_, &ApiClient::authenticationFailed, this,
            &SessionController::handleAuthenticationFailure);
    connect(this, &SessionController::stateChanged, this,
            &SessionController::actionsChanged);
    if (thread_ != nullptr) {
        connect(thread_, &ThreadModel::countChanged, this,
                &SessionController::actionsChanged);
    }
    connect(&profile_, &ProfileController::changed, this,
            &SessionController::actionsChanged);
    connect(&saved_, &EndpointFeed::stateChanged, this,
            &SessionController::actionsChanged);

    profile_.setClient(client_);
    search_.setClient(client_);
    moderation_.setClient(client_);
    saved_.setClient(client_);
    conversations_.setClient(client_);
    lists_.setClient(client_);
    editHistory_.setClient(client_);
    interactions_.setClient(client_);

    connect(&profile_, &ProfileController::actionFailed, this,
            &SessionController::toast);
    connect(&moderation_, &ModerationController::failed, this,
            &SessionController::toast);
    connect(&lists_, &ListsModel::failed, this, &SessionController::toast);
    connect(&moderation_, &ModerationController::reportSubmitted, this, [this] {
        Q_EMIT toast(tr("Report sent to the moderators of %1.").arg(serverName_));
    });
    connect(&search_, &SearchController::hashtagRequested, this,
            &SessionController::openHashtag);
    connect(&profile_, &ProfileController::mentionRequested, this,
            [this](const QString& handle) {
                if (composer_ != nullptr) {
                    composer_->setBody(handle + u' ');
                }
            });

    if (composer_ != nullptr) {
        composer_->setUploader(uploader_);
        connect(composer_, &ComposerController::scheduledPostCreated, this,
                [this](const QString&, const QDateTime& when) {
                    Q_EMIT toast(tr("Scheduled for %1.")
                                     .arg(QLocale::system().toString(
                                         when, QLocale::ShortFormat)));
                });
    }

    connect(oauth_, &network::OAuthFlow::failed, this, [this](const QString& why) {
        setState(State::Connected, why);
    });
    connect(oauth_, &network::OAuthFlow::succeeded, this,
            [this](const QString& token, const models::Account& me,
                   const network::ClientRegistration&) {
                store::StoredAccount stored;
                stored.instanceHost    = apiBase_.host();
                stored.apiBase         = apiBase_;
                stored.handle          = me.handleWithHost(apiBase_.host());
                stored.displayName     = me.bestName();
                stored.avatarUrl       = me.avatar ? me.avatar->toString() : QString();
                stored.serverAccountId = me.id;
                stored.capabilities    = capabilities_;
                adoptAccount(stored, token);
            });

    for (const models::FeedMode mode :
         {models::FeedMode::Photos, models::FeedMode::Video,
          models::FeedMode::Shorts, models::FeedMode::Audio,
          models::FeedMode::News}) {
        feeds_.insert(mode, new FeedController(mode, client_, this));
    }

    if (composer_ != nullptr) {
        composer_->setClient(client_);
        // A new post goes at the head of the timeline it was written in,
        // without waiting for the next refresh.
        connect(composer_, &ComposerController::posted, this,
                [this](const QString&) { fetch(true); });
    }

    // 03 §6 — switching must be instantaneous from cache, so the last
    // account is restored and painted before any network call.
    restoreLastAccount();
}

FeedController* SessionController::feed(models::FeedMode mode)
{
    return feeds_.value(mode, nullptr);
}

void SessionController::configureFeeds()
{
    for (FeedController* feed : std::as_const(feeds_)) {
        feed->configure(capabilities_, repo_.get(), accountId_, signedIn());
    }
}

void SessionController::rewireForAccount()
{
    // Everything that holds per-account state is pointed at the new account
    // here, in one place. A service missed in one of the three call sites
    // that used to do this by hand is a service still talking to the
    // previous server.
    configureFeeds();
    settings_->setAccountId(accountId_);
    settings_->setCapabilities(capabilities_);
    moderation_.setServerRules(serverRules_);
    profile_.setRepository(repo_.get(), accountId_);
    profile_.setSelfAccountId(account_.serverAccountId);
    profile_.close();
    search_.setSignedIn(signedIn());
    search_.clear();
    saved_.close();
    conversations_.clear();
    lists_.clear();
    editHistory_.clear();
    interactions_.clear();
    if (signedIn()) {
        lists_.refresh();
    }
    if (composer_ != nullptr) {
        composer_->setLimits(capabilities_.limits);
        composer_->setSignedIn(signedIn());
    }
    uploader_->setLimits(capabilities_.limits);
    translation_->setCapabilities(capabilities_);
    // The limit is the server's; switching account switches it. Reading
    // anonymously never counts, because nobody is signed in.
    breakReminder_->setLimitMinutes(capabilities_.breakReminderMinutes);
    breakReminder_->setSignedIn(signedIn());

    // 08 §2 — the socket is only opened where a URL was advertised. Against
    // Nextcloud Social this does nothing at all, which is the point: no
    // request, no timer, no log line per minute.
    streaming_->configure(capabilities_, token_);
    startSync();
    Q_EMIT syncChanged();
}

void SessionController::startSync()
{
    if (!signedIn() || state_ != State::Connected) {
        return;
    }
    if (capabilities_.streamingUrl.has_value()
        && !capabilities_.streamingUrl->isEmpty()) {
        streaming_->start();
        streaming_->subscribe(network::StreamingClient::Stream::User);
        streaming_->subscribe(network::StreamingClient::Stream::UserNotification);
    }
    pollTimer_.start(settings_->pollIntervalSeconds() * 1000);
}

void SessionController::stopSync()
{
    pollTimer_.stop();
    streaming_->stop();
}

QString SessionController::syncText() const
{
    if (!connected()) {
        return {};
    }
    if (streaming_->connected()) {
        return tr("Live");
    }
    if (!signedIn()) {
        return {};
    }
    // Deliberately not "Offline" and not a broken live dot: this is the
    // normal, healthy state against the primary target server.
    return tr("Checks every %n second(s)", nullptr,
              settings_->pollIntervalSeconds());
}

bool SessionController::live() const { return streaming_->connected(); }

bool SessionController::translationAvailable() const
{
    return translation_->isAvailable() && translation_->isEnabled();
}

QString SessionController::timelineName() const
{
    // The web app's words: "My Feed" for the home timeline, "Global" for the
    // federated one a guest reads.
    return signedIn() || expired_ ? tr("My Feed") : tr("Global");
}

QNetworkAccessManager* SessionController::networkAccessManager() const
{
    return client_->networkAccessManager();
}

QString SessionController::credentialStore() const
{
    return platform::CredentialStore::instance().describe();
}

void SessionController::adoptAccount(const store::StoredAccount& stored,
                                     const QString& token)
{
    account_ = stored;
    token_   = token;
    // A fresh sign-in is the answer to an expired one; the row upserted
    // below carries needs_reauthentication = false.
    expired_ = false;
    account_.needsReauthentication = false;

    if (accounts_) {
        account_.id = accounts_->upsert(account_);
    }
    if (!account_.id.isEmpty()) {
        platform::CredentialStore::instance().store(
            QString::fromLatin1(platform::CredentialStore::kTokenService),
            account_.id, token);
        QSettings().setValue(QStringLiteral("session/lastAccountId"), account_.id);
        accountId_ = account_.id;
    }
    timelineKey_ = QStringLiteral("home");
    client_->setApiBase(account_.apiBase);
    client_->setAccessToken(token);
    capabilities_ = account_.capabilities;

    setState(State::Connected, tr("Signed in as %1").arg(account_.handle));
    rewireForAccount();
    loadFromCache();
    fetch(true);
    refreshNotifications();
    conversations_.refresh();
}

void SessionController::restoreLastAccount()
{
    if (!accounts_) {
        return;
    }
    const QString lastId =
        QSettings().value(QStringLiteral("session/lastAccountId")).toString();
    if (lastId.isEmpty()) {
        return;
    }
    const auto stored = accounts_->byId(lastId);
    if (!stored || !stored->isValid()) {
        return;
    }
    const auto token = platform::CredentialStore::instance().retrieve(
        QString::fromLatin1(platform::CredentialStore::kTokenService), lastId);
    account_     = *stored;
    accountId_   = stored->id;
    timelineKey_ = QStringLiteral("home");
    apiBase_     = stored->apiBase;
    serverName_  = stored->instanceHost;
    capabilities_ = stored->capabilities;
    client_->setApiBase(stored->apiBase);
    if (!token) {
        // The row survives with its cache intact and is marked, rather than
        // being deleted — 03 §6. Its posts stay on screen and the shell
        // offers to sign in again.
        accounts_->setNeedsReauthentication(lastId, true);
        account_.needsReauthentication = true;
        expired_ = true;
        // What is on screen is this account's cache or nothing: never the
        // sample posts under a real account's name.
        model_->setStatuses({});
        setState(State::Connected, tr("Your sign-in has expired"));
        rewireForAccount();
        loadFromCache();
        return;
    }
    token_       = *token;
    client_->setAccessToken(*token);

    setState(State::Connected, tr("Signed in as %1").arg(stored->handle));
    rewireForAccount();
    loadFromCache();
    fetch(true);
    refreshNotifications();
    conversations_.refresh();
    refreshInstance();
}

void SessionController::refreshInstance()
{
    const QString accountId = account_.id;
    client_->instance().then(this, [this, accountId](
                                       const network::Result<models::Instance>& r) {
        // A failed refresh keeps the stored value; an answer for an account
        // that has since been switched away from is not this account's.
        if (!r || accountId.isEmpty() || account_.id != accountId) {
            return;
        }
        if (capabilities_.breakReminderMinutes == r->breakReminderMinutes) {
            return;
        }
        capabilities_.breakReminderMinutes = r->breakReminderMinutes;
        account_.capabilities.breakReminderMinutes = r->breakReminderMinutes;
        if (accounts_) {
            accounts_->upsert(account_);
        }
        breakReminder_->setLimitMinutes(capabilities_.breakReminderMinutes);
    });
}

void SessionController::signIn()
{
    if (apiBase_.isEmpty()) {
        setState(State::Failed, tr("Connect to a server first."));
        return;
    }
    setState(State::SigningIn, tr("Waiting for your browser\u2026"));
    oauth_->start(apiBase_, apiBase_.host());
}

void SessionController::signOut()
{
    const QString id = account_.id;
    const QString revokedToken = token_;
    const QString instanceHost = account_.instanceHost;
    if (!id.isEmpty()) {
        platform::CredentialStore::instance().remove(
            QString::fromLatin1(platform::CredentialStore::kTokenService), id);
        if (accounts_) {
            accounts_->remove(id);
        }
    }
    QSettings().remove(QStringLiteral("session/lastAccountId"));
    account_ = {};
    token_.clear();
    expired_ = false;
    breakReminder_->setSignedIn(false);
    client_->setAccessToken({});
    accountId_   = QStringLiteral("local-public");
    timelineKey_ = QStringLiteral("public:federated");
    model_->setStatuses({});
    stopSync();
    // Everything that could hold this account's content goes with it. A
    // bookmarks list still on screen after sign-out is a privacy bug.
    saved_.close();
    conversations_.clear();
    lists_.clear();
    editHistory_.clear();
    interactions_.clear();
    profile_.close();
    search_.clear();
    moderation_.cancelReport();
    translation_->clearCache();
    setState(apiBase_.isEmpty() ? State::Idle : State::Connected, tr("Signed out"));
    search_.setSignedIn(false);
    if (composer_ != nullptr) {
        composer_->setSignedIn(false);
    }
    // 03 §4 — the token is revoked on the server too, so a copy that
    // leaked anywhere stops working. Sent after the local token is gone, so
    // it carries no bearer; a failure does not block signing out.
    if (!revokedToken.isEmpty()) {
        revokeToken(instanceHost, revokedToken);
    }
    if (!apiBase_.isEmpty()) {
        loadFromCache();
        fetch(true);
    }
}

void SessionController::revokeToken(const QString& instanceHost, const QString& token)
{
    const auto stored = platform::CredentialStore::instance().retrieve(
        QString::fromLatin1(platform::CredentialStore::kClientService), instanceHost);
    if (!stored) {
        return;   // no registration to revoke with
    }
    const network::ClientRegistration registration = network::ClientRegistration::fromJson(
        QJsonDocument::fromJson(stored->toUtf8()).object());
    if (!registration.isValid()) {
        return;
    }
    client_->send(Endpoint::oauth::revoke(registration.clientId,
                                          registration.clientSecret, token))
        .then(this, [](const network::Result<network::Response>& r) {
            if (!r) {
                qCInfo(lcSession) << "token revocation failed:" << r.error().toString();
            }
        });
}

void SessionController::handleAuthenticationFailure()
{
    if (!signedIn()) {
        return;   // a guest's 401 is the server's policy, not an expiry
    }
    const QString accountId = account_.id;
    client_->account(Endpoint::accounts::verifyCredentials())
        .then(this, [this, accountId](const network::Result<models::Account>& r) {
            if (account_.id != accountId || !signedIn()) {
                return;
            }
            if (r || r.error().httpStatus != 401) {
                // The token is good, or the server could not say: re-arm, so
                // the next 401 is looked at again.
                client_->setAccessToken(token_);
                return;
            }
            expireSession();
        });
}

void SessionController::expireSession()
{
    expired_ = true;
    token_.clear();
    client_->setAccessToken({});
    account_.needsReauthentication = true;
    if (accounts_ && !account_.id.isEmpty()) {
        accounts_->setNeedsReauthentication(account_.id, true);
    }
    stopSync();
    // The account, its row and its cache stay; only what would act as it
    // stops, until the person signs in again.
    breakReminder_->setSignedIn(false);
    search_.setSignedIn(false);
    if (composer_ != nullptr) {
        composer_->setSignedIn(false);
    }
    configureFeeds();
    setState(State::Connected, tr("Your sign-in has expired"));
}

SessionController::~SessionController()
{
    // The socket and the timer both outlive the QML that reads them unless
    // they are stopped here; a poll that fires during teardown reaches a
    // half-destroyed model.
    stopSync();
}

void SessionController::setState(State state, const QString& text)
{
    state_ = state;
    statusText_ = text;
    Q_EMIT stateChanged();
}

void SessionController::loadFromCache()
{
    if (!repo_) {
        return;   // memory-only: the model already holds what was fetched
    }
    auto cached = repo_->statuses(accountId_, timelineKey_, 200);
    if (!cached.isEmpty()) {
        model_->setStatuses(std::move(cached));
    }
}

void SessionController::connectToServer(const QString& typed)
{
    if (state_ == State::Probing) {
        return;
    }
    attempted_.clear();
    serverName_ = ServerProbe::normaliseInput(typed);
    if (serverName_.isEmpty()) {
        setState(State::Failed, tr("That doesn't look like a server address."));
        return;
    }
    // The sample content must not outlive the decision to connect: showing
    // fictional posts under a real server's name is worse than showing none.
    model_->setStatuses({});
    if (thread_ != nullptr) {
        thread_->clear();
    }
    for (FeedController* feed : std::as_const(feeds_)) {
        feed->clear();
    }
    setState(State::Probing, tr("Looking for the API…"));

    // 03 §2 — the probe runs every candidate concurrently and the lowest
    // numbered success wins, so an instance without the rewrite rules is
    // found rather than reported as missing.
    probe_->discover(typed).then(this, [this](
                                          const network::Result<ServerProbe::Outcome>& r) {
        if (!r) {
            attempted_ = {};
            setState(State::Failed, r.error().serverMessage.isEmpty()
                                        ? tr("No server answered.")
                                        : r.error().serverMessage);
            return;
        }
        apiBase_ = r->apiBase;
        attempted_ = r->attempted;
        serverName_ = r->instance.title.isEmpty() ? serverName_ : r->instance.title;
        client_->setApiBase(apiBase_);

        serverRules_.clear();
        for (const models::InstanceRule& rule : r->instance.rules) {
            serverRules_.append(QVariantMap{{QStringLiteral("id"), rule.id},
                                            {QStringLiteral("text"), rule.text},
                                            {QStringLiteral("hint"), rule.hint}});
        }

        probe_->detectCapabilities(apiBase_, r->instance)
            .then(this, [this](const network::Result<models::ServerCapabilities>& caps) {
                if (caps) {
                    capabilities_ = *caps;
                }
                setState(State::Connected, tr("Connected"));
                rewireForAccount();
                loadFromCache();
                fetch(true);
            });
    });
}

void SessionController::refresh()
{
    if (state_ == State::Connected) {
        fetch(true);
    }
}

void SessionController::loadOlder()
{
    if (state_ == State::Connected) {
        fetch(false);
    }
}

void SessionController::fetch(bool atHead)
{
    // An expired account keeps showing its cached feed; fetching now would
    // read the public timeline into it.
    if (fetching_ || expired_) {
        return;
    }
    fetching_ = true;

    constexpr int kLimit = 40;
    // 03 §6 — home when signed in, the federated public timeline when not.
    Endpoint endpoint = signedIn() ? Endpoint::timelines::home()
                                   : Endpoint::timelines::pub(false);
    const QString anchorNewest =
        repo_ ? repo_->newestId(accountId_, timelineKey_) : QString();
    const QString anchorOldest =
        repo_ ? repo_->oldestId(accountId_, timelineKey_) : QString();

    // 08 §8 rule 1 — never insert without an anchor. Every fetch is min_id
    // from the newest cached entry, max_id from the oldest, or a cold load.
    if (atHead) {
        endpoint.paged(kLimit, {}, anchorNewest);
    } else {
        endpoint.paged(kLimit, anchorOldest);
    }

    setState(State::Connected, atHead ? tr("Refreshing…") : tr("Loading older…"));

    client_->statuses(endpoint).then(this, [this, atHead](
                                              const network::Result<
                                                  network::Paginated<models::Status>>& r) {
        fetching_ = false;
        if (!r) {
            setState(State::Connected,
                     tr("Couldn't refresh: %1").arg(r.error().toString()));
            return;
        }
        const bool pageWasFull = r->items.size() >= 40;
        const auto merged = repo_->merge(accountId_, timelineKey_, r->items,
                                         atHead, pageWasFull);
        loadFromCache();

        QString text = tr("%n post(s)", nullptr, model_->rowCount());
        if (merged.gapInserted) {
            text += tr(" · gap inserted");
        }
        if (r->decodeFailures > 0) {
            text += tr(" · %n skipped", nullptr, r->decodeFailures);
        }
        setState(State::Connected, text);
    });
}

void SessionController::openThread(const QString& statusId)
{
    if (thread_ == nullptr || statusId.isEmpty()) {
        return;
    }
    openThreadId_ = statusId;
    loadThread(statusId, false);
}

void SessionController::loadThread(const QString& statusId, bool refresh)
{
    // Paint from what is already known before asking the server, so the
    // thread appears immediately and fills in — 01 §6. A list on screen has
    // the freshest copy; the cache has one for Home.
    std::optional<models::Status> focused;
    if (refresh) {
        focused = thread_->focusedStatus();
    }
    if (!focused) {
        focused = findStatus(statusId);
    }
    if (focused && !refresh) {
        thread_->setThread(*focused, {}, {});
    }
    thread_->setLoading(true);

    client_->send(network::Endpoint::statuses::context(statusId))
        .then(this, [this, statusId, focused](const network::Result<network::Response>& r) {
            if (openThreadId_ != statusId) {
                return;   // closed, or another thread opened since
            }
            if (!r) {
                thread_->setError(r.error().serverMessage.isEmpty()
                                      ? r.error().toString()
                                      : r.error().serverMessage);
                return;
            }
            const QJsonObject o = r->object();
            const auto ancestors =
                models::lossyArray<models::Status>(o.value(u"ancestors").toArray());
            const auto descendants =
                models::lossyArray<models::Status>(o.value(u"descendants").toArray());

            if (focused) {
                thread_->setThread(*focused, ancestors, descendants);
                thread_->setLoading(false);
            }
            // G30 — the opened post as the server has it now: the cached copy
            // carries neither the posting app nor counts newer than the last
            // refresh. Not cached at all, it is fetched before rendering
            // rather than showing a thread with a hole in the middle.
            client_->status(network::Endpoint::statuses::fetch(statusId))
                .then(this, [this, statusId, ancestors, descendants, focused](
                                const network::Result<models::Status>& s) {
                    if (openThreadId_ != statusId) {
                        return;
                    }
                    if (!s) {
                        if (!focused) {
                            thread_->setError(s.error().toString());
                        }
                        return;
                    }
                    if (focused) {
                        adoptFreshStatus(*s);
                    } else {
                        thread_->setThread(*s, ancestors, descendants);
                        thread_->setLoading(false);
                    }
                    // 05 §5 — Nextcloud Social leaves a link unfurled later
                    // out of the payload; its card is a route of its own.
                    const models::Status& shown = s->displayed();
                    if (!shown.card && shown.attachments.isEmpty()
                        && shown.content.contains(QLatin1String("href"))) {
                        const QString id = shown.id;
                        client_->send(network::Endpoint::statuses::card(id))
                            .then(this, [this, id](const network::Result<network::Response>& c) {
                                if (!c) {
                                    return;
                                }
                                auto card = models::Card::fromJson(c->object());
                                if (!card || !card->url.isValid()) {
                                    return;
                                }
                                for (TimelineModel* m : timelineModels()) {
                                    m->modifyStatus(id, [&card](models::Status& st) {
                                        st.card = *card;
                                    });
                                }
                            });
                    }
                });
        });
}

void SessionController::adoptFreshStatus(const models::Status& fresh)
{
    for (TimelineModel* m : timelineModels()) {
        m->replaceStatus(fresh);
    }
    if (repo_ && repo_->status(accountId_, fresh.displayed().id)) {
        repo_->updateStatus(accountId_, fresh.displayed());
    }
}

// ---- The thread's reply field. G30. ----------------------------------------

QString SessionController::quickReplyText(const QString& statusId, const QString& typed)
{
    const QString words = typed.trimmed();
    const auto status = findStatus(statusId);
    if (!status) {
        return words;
    }
    // Everybody the post names, author first, but never the reader: the
    // composer's rule, and the web app's.
    QStringList handles;
    const auto addressee = [this, &handles, &words](const QString& id, const QString& acct) {
        if (acct.isEmpty() || (!account_.serverAccountId.isEmpty()
                               && id == account_.serverAccountId)) {
            return;
        }
        const QString handle = u'@' + acct;
        if (handles.contains(handle, Qt::CaseInsensitive)
            || words.contains(handle, Qt::CaseInsensitive)) {
            return;
        }
        handles.append(handle);
    };
    addressee(status->account.id, status->account.acct);
    for (const models::Mention& m : status->mentions) {
        addressee(m.id, m.acct);
    }
    if (handles.isEmpty()) {
        return words;
    }
    return handles.join(u' ') + u' ' + words;
}

int SessionController::quickReplyRemaining(const QString& statusId, const QString& typed)
{
    const auto status = findStatus(statusId);
    const QString spoiler = status ? status->spoilerText : QString();
    return capabilities_.limits.maxCharacters
         - models::ComposerText::characterCount(quickReplyText(statusId, typed), spoiler,
                                                capabilities_.limits);
}

void SessionController::sendQuickReply(const QString& statusId, const QString& typed)
{
    const auto status = findStatus(statusId);
    if (!status || quickReplySending_ || typed.trimmed().isEmpty() || !signedIn()) {
        return;
    }
    if (quickReplyRemaining(statusId, typed) < 0) {
        Q_EMIT quickReplyFailed(tr("Your reply is too long for this server."));
        return;
    }
    const QString text = quickReplyText(statusId, typed);
    if (text != quickReplyAttempt_ || quickReplyKey_.isEmpty()) {
        quickReplyAttempt_ = text;
        quickReplyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    // As private as what it answers: the composer's default is public, so
    // the post's own visibility decides.
    static const QStringList known{QStringLiteral("public"), QStringLiteral("unlisted"),
                                   QStringLiteral("private"), QStringLiteral("direct")};
    QJsonObject payload;
    payload[u"status"] = text;
    payload[u"in_reply_to_id"] = status->id;
    payload[u"visibility"] = known.contains(status->visibilityRaw) ? status->visibilityRaw
                                                                   : QStringLiteral("public");
    if (status->hasContentWarning()) {
        payload[u"spoiler_text"] = status->spoilerText;
    }
    if (status->sensitive) {
        payload[u"sensitive"] = true;
    }
    quickReplySending_ = true;
    Q_EMIT quickReplyChanged();
    const QString accountId = account_.id;
    const QString parentId = status->id;
    client_->send(Endpoint::statuses::create(payload, quickReplyKey_))
        .then(this, [this, accountId, parentId](const network::Result<network::Response>& r) {
            quickReplySending_ = false;
            Q_EMIT quickReplyChanged();
            if (account_.id != accountId) {
                return;
            }
            if (!r) {
                const QString why = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                      : r.error().serverMessage;
                Q_EMIT quickReplyFailed(
                    tr("Your reply could not be sent. Your text has been kept. %1").arg(why));
                return;
            }
            quickReplyAttempt_.clear();
            quickReplyKey_.clear();
            for (TimelineModel* m : timelineModels()) {
                m->modifyStatus(parentId, [](models::Status& s) { ++s.repliesCount; });
            }
            Q_EMIT quickReplySent(parentId);
            if (!openThreadId_.isEmpty()) {
                loadThread(openThreadId_, true);
            }
        });
}

void SessionController::expandQuickReply(const QString& statusId, const QString& typed)
{
    const QString draft = typed.trimmed().isEmpty() ? QString()
                                                    : quickReplyText(statusId, typed);
    if (prepareReply(statusId, draft)) {
        Q_EMIT composeRequested();
    }
}

void SessionController::loadQuote(const QString& statusId)
{
    QString quotedId;
    for (const TimelineModel* m : timelineModels()) {
        quotedId = m->pendingQuoteId(statusId);
        if (!quotedId.isEmpty()) {
            break;
        }
    }
    if (quotedId.isEmpty() || quotesRequested_.contains(quotedId)) {
        return;
    }
    quotesRequested_.insert(quotedId);
    // A failure leaves the row saying the post is not available, rather
    // than asking again every time it scrolls by.
    client_->status(Endpoint::statuses::fetch(quotedId))
        .then(this, [this, quotedId](const network::Result<models::Status>& r) {
            quotesRequested_.remove(quotedId);
            const std::optional<models::Status> quoted =
                r ? std::optional<models::Status>(r->displayed()) : std::nullopt;
            for (TimelineModel* m : timelineModels()) {
                m->setQuote(quotedId, quoted);
            }
        });
}

void SessionController::closeThread()
{
    openThreadId_.clear();
    if (thread_ != nullptr) {
        thread_->clear();
    }
}

// ---- Post actions. 05 §4, 08 §8 rule 5. -----------------------------------

QList<TimelineModel*> SessionController::timelineModels()
{
    QList<TimelineModel*> out{model_};
    for (FeedController* feed : std::as_const(feeds_)) {
        out.append(feed->model());
    }
    out.append(profile_.timeline());
    out.append(saved_.model());
    out.append(search_.statuses());
    // G30 — the open thread is a list like any other.
    if (thread_ != nullptr) {
        out.append(thread_);
    }
    return out;
}

std::optional<models::Status> SessionController::findStatus(const QString& statusId)
{
    if (statusId.isEmpty()) {
        return std::nullopt;
    }
    for (const TimelineModel* m : timelineModels()) {
        if (auto s = m->statusById(statusId)) {
            return s;
        }
    }
    if (repo_) {
        if (auto s = repo_->status(accountId_, statusId)) {
            return s->displayed();
        }
    }
    return std::nullopt;
}

std::optional<bool> SessionController::currentInteraction(
    const QString& statusId, TimelineModel::Interaction which)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return std::nullopt;
    }
    switch (which) {
    case TimelineModel::Interaction::Favourite: return status->favourited;
    case TimelineModel::Interaction::Boost:     return status->reblogged;
    case TimelineModel::Interaction::Bookmark:  return status->bookmarked;
    }
    return std::nullopt;
}

void SessionController::setInteractionEverywhere(const QString& statusId,
                                                 TimelineModel::Interaction which,
                                                 bool on)
{
    for (TimelineModel* m : timelineModels()) {
        m->setInteraction(statusId, which, on);
    }
    if (repo_) {
        const QString column = which == TimelineModel::Interaction::Favourite
                                   ? QStringLiteral("favourited")
                             : which == TimelineModel::Interaction::Boost
                                   ? QStringLiteral("reblogged")
                                   : QStringLiteral("bookmarked");
        repo_->setInteraction(accountId_, statusId, column, on, on ? 1 : -1);
    }
}

void SessionController::runInteraction(const QString& statusId,
                                       TimelineModel::Interaction which)
{
    using Interaction = TimelineModel::Interaction;
    const auto current = currentInteraction(statusId, which);
    if (!current) {
        return;   // nothing on screen holds this post
    }
    if (!signedIn()) {
        // Reading anonymously, or after the sign-in expired: the action
        // cannot reach the server, so nothing changes and the reason is said.
        Q_EMIT toast(which == Interaction::Favourite ? tr("Sign in to like posts.")
                     : which == Interaction::Boost   ? tr("Sign in to boost posts.")
                                                     : tr("Sign in to bookmark posts."));
        return;
    }
    const bool on = !*current;
    setInteractionEverywhere(statusId, which, on);   // optimistic

    const Endpoint endpoint =
        which == Interaction::Favourite ? Endpoint::statuses::favourite(statusId, on)
        : which == Interaction::Boost   ? Endpoint::statuses::reblog(statusId, on)
                                        : Endpoint::statuses::bookmark(statusId, on);
    const QString accountId = account_.id;
    client_->send(endpoint).then(this, [this, statusId, which, on, accountId](
                                           const network::Result<network::Response>& r) {
        if (r || account_.id != accountId) {
            return;
        }
        setInteractionEverywhere(statusId, which, !on);   // put it back, and say why
        const QString why = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                              : r.error().serverMessage;
        QString what;
        switch (which) {
        case Interaction::Favourite:
            what = on ? tr("Couldn't like this post: %1") : tr("Couldn't unlike this post: %1");
            break;
        case Interaction::Boost:
            what = on ? tr("Couldn't boost this post: %1")
                      : tr("Couldn't undo the boost: %1");
            break;
        case Interaction::Bookmark:
            what = on ? tr("Couldn't bookmark this post: %1")
                      : tr("Couldn't remove the bookmark: %1");
            break;
        }
        Q_EMIT toast(what.arg(why));
    });
}

void SessionController::toggleFavourite(const QString& statusId)
{
    runInteraction(statusId, TimelineModel::Interaction::Favourite);
}

void SessionController::toggleBoost(const QString& statusId)
{
    const auto boosted = currentInteraction(statusId, TimelineModel::Interaction::Boost);
    if (!boosted) {
        return;
    }
    // Settings → Reading → Ask before boosting. A boost puts someone else's
    // post in front of everyone who follows you, so it can be made to ask;
    // taking one back never needs asking.
    if (!*boosted && signedIn() && settings_->confirmBeforeBoosting()) {
        const auto status = findStatus(statusId);
        Q_EMIT boostConfirmationRequested(statusId,
                                          status ? status->account.bestName() : QString());
        return;
    }
    runInteraction(statusId, TimelineModel::Interaction::Boost);
}

void SessionController::confirmBoost(const QString& statusId)
{
    const auto boosted = currentInteraction(statusId, TimelineModel::Interaction::Boost);
    if (boosted && !*boosted) {
        runInteraction(statusId, TimelineModel::Interaction::Boost);
    }
}

void SessionController::toggleBookmark(const QString& statusId)
{
    runInteraction(statusId, TimelineModel::Interaction::Bookmark);
}

void SessionController::openInBrowser(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (status && status->url && status->url->isValid()) {
        openExternally(*status->url);
    }
}

// ---- The post menu. G31. --------------------------------------------------

bool SessionController::isOwnStatus(const QString& statusId)
{
    if (!signedIn() || account_.serverAccountId.isEmpty()) {
        return false;
    }
    const auto status = findStatus(statusId);
    return status && status->account.id == account_.serverAccountId;
}

void SessionController::copyText(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return;
    }
    QString text = html::Parser::parseStatus(*status).plain;
    if (status->hasContentWarning()) {
        text = status->spoilerText.trimmed() + QStringLiteral("\n\n") + text;
    }
    QGuiApplication::clipboard()->setText(text);
    Q_EMIT toast(tr("Copied"));
}

void SessionController::openLinkInBrowser(const QString& url)
{
    const QUrl target(url);
    if (target.isValid()
        && (target.scheme() == QLatin1String("https") || target.scheme() == QLatin1String("http"))) {
        openExternally(target);
    }
}

void SessionController::toggleMuteConversation(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status || !signedIn()) {
        return;
    }
    const bool on = !status->muted;
    const QString accountId = account_.id;
    client_->send(Endpoint::statuses::muteConversation(status->id, on))
        .then(this, [this, accountId, id = status->id, on](
                        const network::Result<network::Response>& r) {
            if (account_.id != accountId) {
                return;
            }
            if (!r) {
                const QString why = r.error().serverMessage.isEmpty()
                                        ? r.error().toString() : r.error().serverMessage;
                Q_EMIT toast((on ? tr("Couldn't mute the conversation: %1")
                                 : tr("Couldn't unmute the conversation: %1")).arg(why));
                return;
            }
            for (TimelineModel* m : timelineModels()) {
                m->modifyStatus(id, [on](models::Status& st) { st.muted = on; });
            }
            if (repo_) {
                if (auto cached = repo_->status(accountId_, id)) {
                    cached->muted = on;
                    repo_->updateStatus(accountId_, *cached);
                }
            }
            Q_EMIT toast(on ? tr("Conversation muted") : tr("Conversation unmuted"));
        });
}

void SessionController::togglePin(const QString& statusId)
{
    if (!isOwnStatus(statusId)) {
        return;
    }
    const auto status = findStatus(statusId);
    const bool on = !status->pinned;
    const QString accountId = account_.id;
    client_->send(Endpoint::statuses::pin(status->id, on))
        .then(this, [this, accountId, id = status->id, on](
                        const network::Result<network::Response>& r) {
            if (account_.id != accountId) {
                return;
            }
            if (!r) {
                // The server's own words matter here: a pin limit is said by
                // the server, not guessed at.
                const QString why = r.error().serverMessage.isEmpty()
                                        ? r.error().toString() : r.error().serverMessage;
                Q_EMIT toast((on ? tr("Couldn't pin the post: %1")
                                 : tr("Couldn't unpin the post: %1")).arg(why));
                return;
            }
            for (TimelineModel* m : timelineModels()) {
                m->modifyStatus(id, [on](models::Status& st) { st.pinned = on; });
            }
            if (repo_) {
                if (auto cached = repo_->status(accountId_, id)) {
                    cached->pinned = on;
                    repo_->updateStatus(accountId_, *cached);
                }
            }
            Q_EMIT toast(on ? tr("Pinned to your profile") : tr("Unpinned from your profile"));
        });
}

void SessionController::requestDelete(const QString& statusId)
{
    if (isOwnStatus(statusId)) {
        Q_EMIT deleteConfirmationRequested(findStatus(statusId)->id);
    }
}

void SessionController::deleteStatus(const QString& statusId)
{
    if (!isOwnStatus(statusId)) {
        return;
    }
    const QString accountId = account_.id;
    client_->send(Endpoint::statuses::remove(statusId))
        .then(this, [this, accountId, statusId](const network::Result<network::Response>& r) {
            if (account_.id != accountId) {
                return;
            }
            if (!r) {
                const QString why = r.error().serverMessage.isEmpty()
                                        ? r.error().toString() : r.error().serverMessage;
                Q_EMIT toast(tr("Couldn't delete the post. It is still up. %1").arg(why));
                return;
            }
            // 08 §8 rule 3 — out of every list and the cache. The open thread
            // about it has nothing left to show.
            const bool wasOpen = thread_ != nullptr && thread_->focusedStatusId() == statusId;
            for (TimelineModel* m : timelineModels()) {
                m->removeStatus(statusId);
            }
            if (repo_) {
                repo_->removeStatus(accountId_, statusId);
            }
            if (wasOpen) {
                closeThread();
            }
            Q_EMIT toast(tr("Post deleted"));
        });
}

void SessionController::requestBlockAuthor(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (status && signedIn() && !isOwnStatus(statusId)) {
        Q_EMIT moderationConfirmationRequested(QStringLiteral("block"), status->account.id,
                                               status->account.bestName());
    }
}

void SessionController::requestMuteAuthor(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (status && signedIn() && !isOwnStatus(statusId)) {
        Q_EMIT moderationConfirmationRequested(QStringLiteral("mute"), status->account.id,
                                               status->account.bestName());
    }
}

void SessionController::blockAccount(const QString& accountId)
{
    moderateAccount(accountId, true);
}

void SessionController::muteAccount(const QString& accountId)
{
    moderateAccount(accountId, false);
}

void SessionController::moderateAccount(const QString& accountId, bool block)
{
    if (!signedIn() || accountId.isEmpty() || accountId == account_.serverAccountId) {
        return;
    }
    QString name;
    for (const TimelineModel* m : timelineModels()) {
        for (int row = 0; row < m->rowCount() && name.isEmpty(); ++row) {
            if (m->accountIdAt(row) == accountId) {
                name = m->authorNameAt(row);
            }
        }
    }
    const QString session = account_.id;
    // Muting is Apple's and the web app's default: notifications too, for
    // good.
    const Endpoint endpoint = block ? Endpoint::accounts::block(accountId, true)
                                    : Endpoint::accounts::mute(accountId, true, 0);
    client_->send(endpoint).then(this, [this, session, accountId, block, name](
                                           const network::Result<network::Response>& r) {
        if (account_.id != session) {
            return;
        }
        if (!r) {
            // A block that failed without a word leaves somebody able to
            // reach a person who believes they no longer can.
            const QString why = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                  : r.error().serverMessage;
            Q_EMIT toast((block ? tr("The block did not go through. They can still see "
                                     "and reach you. %1")
                                : tr("The mute did not go through. Their posts will still "
                                     "appear. %1")).arg(why));
            return;
        }
        const bool threadAboutThem = thread_ != nullptr && thread_->focusedStatus()
                                  && thread_->focusedStatus()->account.id == accountId;
        for (TimelineModel* m : timelineModels()) {
            m->removeAuthor(accountId);
        }
        if (repo_) {
            repo_->removeStatusesByAuthor(accountId_, accountId);
        }
        if (threadAboutThem) {
            closeThread();
        }
        const QString who = name.isEmpty() ? tr("The account") : name;
        Q_EMIT toast(block ? tr("%1 is blocked").arg(who) : tr("%1 is muted").arg(who));
    });
}

bool SessionController::performAction(const QString& actionId)
{
    const QString focused = thread_ != nullptr ? thread_->focusedStatusId() : QString();
    if (actionId.startsWith(QLatin1String("post."))) {
        if (!actionEnabled(actionId)) {
            return true;   // ours, but there is nothing to act on
        }
        if (actionId == QLatin1String("post.reply")) {
            reply(focused);
        } else if (actionId == QLatin1String("post.boost")) {
            toggleBoost(focused);
        } else if (actionId == QLatin1String("post.favourite")) {
            toggleFavourite(focused);
        } else if (actionId == QLatin1String("post.bookmark")) {
            toggleBookmark(focused);
        } else if (actionId == QLatin1String("post.translate")) {
            translateStatus(focused);
        } else if (actionId == QLatin1String("post.copyLink")) {
            if (const auto status = findStatus(focused); status && status->url) {
                QGuiApplication::clipboard()->setText(status->url->toString());
            }
        } else if (actionId == QLatin1String("post.copyText")) {
            copyText(focused);
        } else if (actionId == QLatin1String("post.openInBrowser")) {
            openInBrowser(focused);
        } else if (actionId == QLatin1String("post.delete")) {
            requestDelete(focused);
        } else if (actionId == QLatin1String("post.report")) {
            report(focused);
        } else {
            return false;
        }
        return true;
    }
    if (actionId == QLatin1String("account.profile")) {
        if (signedIn()) {
            openProfile(account_.serverAccountId);
        }
        return true;
    }
    return false;
}

bool SessionController::actionEnabled(const QString& actionId) const
{
    if (actionId.startsWith(QLatin1String("post."))) {
        const auto status = thread_ != nullptr ? thread_->focusedStatus() : std::nullopt;
        if (!status) {
            return false;
        }
        if (actionId == QLatin1String("post.copyLink")
            || actionId == QLatin1String("post.openInBrowser")) {
            return status->url.has_value() && status->url->isValid();
        }
        if (actionId == QLatin1String("post.translate")) {
            return signedIn() && translationAvailable() && !status->language.isEmpty();
        }
        if (actionId == QLatin1String("post.copyText")) {
            return true;
        }
        if (actionId == QLatin1String("post.delete")) {
            // Own posts only — the same rule the row's menu follows.
            return signedIn() && !account_.serverAccountId.isEmpty()
                && status->account.id == account_.serverAccountId;
        }
        return signedIn();
    }
    if (actionId == QLatin1String("file.newPost")
        || actionId == QLatin1String("file.openLink")
        || actionId == QLatin1String("account.profile")) {
        return signedIn();
    }
    if (actionId == QLatin1String("account.signOut")) {
        return signedIn() || expired_;
    }
    if (actionId == QLatin1String("view.refresh")) {
        return connected();
    }
    if (actionId == QLatin1String("view.back")) {
        // Something in the detail column to go back from.
        return profile_.open() || saved_.open()
            || (thread_ != nullptr && !thread_->focusedStatusId().isEmpty());
    }
    if (actionId == QLatin1String("view.notifications")) {
        return signedIn();   // as the sidebar's Activities row
    }
    return true;
}

void SessionController::refreshNotifications()
{
    if (notifications_ == nullptr || !signedIn()) {
        return;
    }
    const QStringList types = NotificationModel::typesFor(notifications_->filter());

    // 05 §7 — prefer v2 grouped; fall back to v1 where the capability is
    // absent. The two payloads are genuinely different shapes.
    const bool grouped = capabilities_.groupedNotifications;
    network::Endpoint endpoint = grouped
        ? network::Endpoint::notifications::listV2(types, {})
        : network::Endpoint::notifications::listV1(types, {});
    endpoint.paged(40);

    client_->send(endpoint).then(this, [this, grouped](
                                          const network::Result<network::Response>& r) {
        if (!r) {
            if (grouped && r.error().httpStatus == 404) {
                // The capability probe said v2 and the server disagrees.
                capabilities_.groupedNotifications = false;
                refreshNotifications();
            }
            return;
        }
        QList<models::Notification> out;
        const QJsonDocument doc = r->json();
        if (doc.isArray()) {
            out = models::lossyArray<models::Notification>(doc.array());
        } else {
            // v2 returns accounts and statuses out of band, keyed by id, so
            // each appears once however many groups reference it.
            const QJsonObject o = doc.object();
            QHash<QString, models::Account> accounts;
            for (const models::Account& a :
                 models::lossyArray<models::Account>(o.value(u"accounts").toArray())) {
                accounts.insert(a.id, a);
            }
            QHash<QString, models::Status> statuses;
            for (const models::Status& s :
                 models::lossyArray<models::Status>(o.value(u"statuses").toArray())) {
                statuses.insert(s.id, s);
            }
            for (const QJsonValue& v : o.value(u"notification_groups").toArray()) {
                auto n = models::Notification::fromGroupedJson(
                    models::readObject(v), accounts, statuses);
                if (n) {
                    out.append(std::move(n.value()));
                }
            }
        }
        notifications_->setNotifications(std::move(out));
    });

    // The badge is the unread group count, capped at 99 by the server.
    client_->send(capabilities_.groupedNotifications
                      ? network::Endpoint::notifications::unreadCountV2()
                      : network::Endpoint::notifications::unreadCountV1())
        .then(this, [this](const network::Result<network::Response>& r) {
            if (r) {
                notifications_->setUnread(r->object().value(u"count").toInt());
            }
        });
}

void SessionController::reply(const QString& statusId)
{
    if (prepareReply(statusId)) {
        Q_EMIT composeRequested();
    }
}

bool SessionController::prepareReply(const QString& statusId, const QString& draft)
{
    if (composer_ == nullptr) {
        return false;
    }
    const auto status = findStatus(statusId);
    if (!status) {
        return false;
    }
    const QString excerpt = html::Parser::parseStatus(*status).plain.left(140);
    composer_->replyTo(status->id, u'@' + status->account.acct, excerpt,
                       status->visibilityRaw.isEmpty() ? QStringLiteral("public")
                                                       : status->visibilityRaw);
    if (!draft.isEmpty()) {
        composer_->setBody(draft);
    }
    return true;
}

// ---- Routing. 05 §5, 09 §6. -------------------------------------------------

void SessionController::setExternalUrlOpener(std::function<void(const QUrl&)> opener)
{
    openExternal_ = std::move(opener);
}

void SessionController::openExternally(const QUrl& url)
{
    if (openExternal_ && url.isValid()) {
        openExternal_(url);
    }
}

void SessionController::activateStatusLink(const QString& statusId, const QString& href)
{
    // The parser resolved the target at parse time, so nothing is re-parsed
    // here — 01 §3. The row is found by id in whichever list holds it.
    QVariantMap target;
    for (const TimelineModel* m : timelineModels()) {
        if (m->indexOfStatus(statusId) >= 0) {
            target = m->linkTarget(statusId, href);
            break;
        }
    }
    const QString kind = target.value(QStringLiteral("kind"), QStringLiteral("url")).toString();
    if (kind == QLatin1String("mention")) {
        activateLink(target.value(QStringLiteral("acct")).toString(), kind);
    } else if (kind == QLatin1String("hashtag")) {
        activateLink(target.value(QStringLiteral("tag")).toString(), kind);
    } else {
        const QString url = target.value(QStringLiteral("url")).toString();
        openUrl(url.isEmpty() ? href : url);
    }
}

void SessionController::activateLink(const QString& href, const QString& kind)
{
    if (kind == QLatin1String("mention")) {
        profile_.openHandle(href);
        return;
    }
    if (kind == QLatin1String("hashtag")) {
        openHashtag(href);
        return;
    }
    openUrl(href);
}

void SessionController::openUrl(const QString& address)
{
    const QUrl url(address);
    if (!url.isValid() || url.scheme().isEmpty()) {
        return;
    }
    const LinkShape shape = classifyLink(url);
    // Looking an address up needs a signed-in account: a guest's search
    // cannot resolve, and an anonymous lookup would tell the server what the
    // reader clicked for no gain.
    if (shape.kind == LinkShape::Kind::Web || !signedIn()) {
        openExternally(url);
        return;
    }
    if (shape.kind == LinkShape::Kind::Hashtag) {
        // A /tags/ page on the reader's own server is that tag; on another
        // host it may be any website's tag page, which is not the reader's
        // to reinterpret.
        const QString own = apiBase_.host().toLower();
        if (!shape.tag.isEmpty() && url.host().toLower() == own) {
            openHashtag(shape.tag);
        } else {
            openExternally(url);
        }
        return;
    }

    const int ticket = ++linkLookup_;
    Q_EMIT toast(tr("Opening in Aloha Social…"));
    // A lookup that has not answered in four seconds is not worth waiting
    // for; the browser is.
    QTimer::singleShot(4000, this, [this, ticket, url] {
        if (ticket == linkLookup_) {
            ++linkLookup_;
            openExternally(url);
        }
    });
    client_->send(Endpoint::misc::search(url.toString(), {}, true, 5))
        .then(this, [this, ticket, url, shape](const network::Result<network::Response>& r) {
            if (ticket != linkLookup_) {
                return;   // timed out, or another link was clicked since
            }
            ++linkLookup_;
            if (!r) {
                openExternally(url);
                return;
            }
            const QJsonObject o = r->object();
            const LinkRoute route = routeFromSearch(
                url, shape,
                models::lossyArray<models::Status>(o.value(u"statuses").toArray()),
                models::lossyArray<models::Account>(o.value(u"accounts").toArray()));
            switch (route.kind) {
            case LinkRoute::Kind::Thread:
                openThread(route.id);
                break;
            case LinkRoute::Kind::Profile:
                openProfile(route.id);
                break;
            case LinkRoute::Kind::Browser:
                openExternally(url);
                break;
            }
        });
}

void SessionController::openAddress(const QString& typed)
{
    const QString input = typed.trimmed();
    if (input.isEmpty()) {
        return;
    }
    if (!signedIn()) {
        Q_EMIT addressFailed(tr("Sign in to open posts and profiles from other servers."));
        return;
    }
    // @name@server or name@server: a handle, resolved by the profile itself.
    static const QRegularExpression handle(
        QStringLiteral("^@?[^@\\s/]+@[^@\\s/]+\\.[^@\\s/]+$"));
    if (handle.match(input).hasMatch()) {
        profile_.openHandle(input);
        Q_EMIT addressOpened();
        return;
    }
    QUrl url(input.contains(QLatin1String("://")) ? input
                                                  : QStringLiteral("https://") + input);
    if (!url.isValid()
        || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))
        || !url.host().contains(u'.')) {
        Q_EMIT addressFailed(tr("That doesn't look like the address of a post or a "
                                "profile."));
        return;
    }
    openingAddress_ = true;
    Q_EMIT openingAddressChanged();
    const QString accountId = account_.id;
    client_->send(Endpoint::misc::search(url.toString(), {}, true, 1))
        .then(this, [this, accountId](const network::Result<network::Response>& r) {
            openingAddress_ = false;
            Q_EMIT openingAddressChanged();
            if (account_.id != accountId) {
                return;
            }
            const QString notFound =
                tr("Your server could not find a post or a profile at that address.");
            if (!r) {
                Q_EMIT addressFailed(notFound);
                return;
            }
            const QJsonObject o = r->object();
            const auto statuses =
                models::lossyArray<models::Status>(o.value(u"statuses").toArray());
            const auto accounts =
                models::lossyArray<models::Account>(o.value(u"accounts").toArray());
            if (!statuses.isEmpty()) {
                openThread(statuses.front().id);
            } else if (!accounts.isEmpty()) {
                openProfile(accounts.front().id);
            } else {
                Q_EMIT addressFailed(notFound);
                return;
            }
            Q_EMIT addressOpened();
        });
}

void SessionController::openProfile(const QString& accountId)
{
    profile_.openAccount(accountId);
}

void SessionController::openHashtag(const QString& tag)
{
    saved_.showHashtag(tag);
}

// ---- Translation. 10 §4. --------------------------------------------------

void SessionController::translateStatus(const QString& statusId)
{
    if (!translationAvailable() || statusId.isEmpty()) {
        return;
    }
    const auto status = findStatus(statusId);
    if (!status) {
        return;
    }
    const QString target = intelligence::TranslationService::targetLanguageFor(
        status->language,
        intelligence::TranslationService::systemPreferredLanguages(), capabilities_);
    if (target.isEmpty()) {
        // 10 §4 — a pair the server does not offer means the action is
        // absent, so reaching here at all is a UI bug rather than a failure
        // to report to the person.
        return;
    }
    translation_->translate(statusId, status->language, target);
}

void SessionController::undoTranslation(const QString& statusId)
{
    translation_->forget(statusId);
    for (TimelineModel* m : timelineModels()) {
        m->clearTranslation(statusId);
    }
}

// ---- Safety and polls -----------------------------------------------------

void SessionController::report(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return;
    }
    // The reported post travels with the report: a moderator needs to see
    // what was reported, not just who.
    moderation_.beginReport(status->account.id, u'@' + status->account.acct,
                            {status->id});
}

void SessionController::voteInPoll(const QString& pollId, const QList<int>& choices)
{
    if (!signedIn() || pollId.isEmpty() || choices.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::polls::vote(pollId, choices))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT toast(tr("Couldn't vote: %1")
                                 .arg(r.error().serverMessage.isEmpty()
                                          ? r.error().toString()
                                          : r.error().serverMessage));
                return;
            }
            // The answer is the poll with the vote counted. It replaces the
            // poll in every list that shows it, and in the cache, so a
            // refresh does not bring back the unvoted copy.
            if (const auto poll = models::Poll::fromJson(r->object())) {
                adoptPoll(*poll);
            }
        });
}

void SessionController::refreshPoll(const QString& pollId)
{
    if (pollId.isEmpty() || !connected()) {
        return;
    }
    client_->send(network::Endpoint::polls::fetch(pollId))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT toast(tr("Couldn't refresh the results: %1")
                                 .arg(r.error().serverMessage.isEmpty()
                                          ? r.error().toString()
                                          : r.error().serverMessage));
                return;
            }
            if (const auto poll = models::Poll::fromJson(r->object())) {
                adoptPoll(*poll);
            }
        });
}

void SessionController::adoptPoll(const models::Poll& poll)
{
    std::optional<models::Status> carrier;
    for (TimelineModel* m : timelineModels()) {
        if (!carrier) {
            carrier = m->statusWithPoll(poll.id);
        }
        m->setPoll(poll);
    }
    if (carrier && repo_ && repo_->status(accountId_, carrier->id)) {
        carrier->poll = poll;
        repo_->updateStatus(accountId_, *carrier);
    }
}

// ---- Edit history and who liked or boosted. G37, G38. ---------------------

void SessionController::openEditHistory(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return;
    }
    editHistory_.load(status->id, status->editedAt.has_value());
    Q_EMIT editHistoryRequested();
}

void SessionController::openInteractions(const QString& statusId, const QString& kind)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return;
    }
    const bool boosts = kind == QLatin1String("boosts");
    const QString wanted = boosts ? QStringLiteral("boosts") : QStringLiteral("favourites");
    if (wanted != interactionsKind_ || status->id != interactionsStatusId_
        || interactions_.rowCount() == 0) {
        interactionsKind_ = wanted;
        interactionsStatusId_ = status->id;
        interactions_.load(boosts ? Endpoint::statuses::rebloggedBy(status->id)
                                  : Endpoint::statuses::favouritedBy(status->id));
        Q_EMIT interactionsChanged();
    }
    Q_EMIT interactionsRequested();
}

void SessionController::disconnectFromServer()
{
    stopSync();
    apiBase_.clear();
    serverName_.clear();
    attempted_.clear();
    setState(State::Idle, {});
}

}  // namespace aloha::ui
