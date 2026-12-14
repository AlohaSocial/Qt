// SPDX-License-Identifier: MIT
#include "aloha/ui/SessionController.h"

#include "aloha/design/DesignTokens.h"
#include "aloha/html/Parser.h"
#include "aloha/platform/CredentialStore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSettings>
#include <QLocale>
#include <QVariantMap>
#include <QSqlQuery>
#include <QStandardPaths>

Q_LOGGING_CATEGORY(lcSession, "aloha.ui.session")

namespace aloha::ui {

using network::ApiClient;
using network::Endpoint;
using network::ServerProbe;

SessionController::SessionController(TimelineModel* model, ThreadModel* thread,
                                     ComposerController* composer,
                                     NotificationModel* notifications,
                                     design::DesignTokens* tokens,
                                     QObject* parent)
    : QObject(parent), model_(model), thread_(thread), composer_(composer),
      notifications_(notifications), tokens_(tokens)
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
                // their words went even when there is only one answer.
                Q_EMIT statusTranslated(statusId, t.content,
                                        tr("Translated by %1").arg(t.providerName));
            });
    connect(translation_, &intelligence::TranslationService::failed, this,
            &SessionController::translationFailed);

    profile_.setClient(client_);
    search_.setClient(client_);
    moderation_.setClient(client_);
    saved_.setClient(client_);
    conversations_.setClient(client_);
    lists_.setClient(client_);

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
    return signedIn() ? tr("Home") : tr("Federated");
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
    if (!token) {
        // The row survives with its cache intact and is marked, rather than
        // being deleted — 03 §6.
        accounts_->setNeedsReauthentication(lastId, true);
        return;
    }
    account_     = *stored;
    token_       = *token;
    accountId_   = stored->id;
    timelineKey_ = QStringLiteral("home");
    apiBase_     = stored->apiBase;
    serverName_  = stored->instanceHost;
    capabilities_ = stored->capabilities;
    client_->setApiBase(stored->apiBase);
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
    profile_.close();
    search_.clear();
    moderation_.cancelReport();
    translation_->clearCache();
    setState(apiBase_.isEmpty() ? State::Idle : State::Connected, tr("Signed out"));
    search_.setSignedIn(false);
    if (composer_ != nullptr) {
        composer_->setSignedIn(false);
    }
    if (!apiBase_.isEmpty()) {
        loadFromCache();
        fetch(true);
    }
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
    if (fetching_) {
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
    // Paint from what is already known before asking the server, so the
    // thread appears immediately and fills in — 01 §6.
    std::optional<models::Status> focused;
    if (repo_) {
        focused = repo_->status(accountId_, statusId);
    }
    if (focused) {
        thread_->setThread(*focused, {}, {});
    }
    thread_->setLoading(true);

    client_->send(network::Endpoint::statuses::context(statusId))
        .then(this, [this, statusId, focused](const network::Result<network::Response>& r) {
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
                return;
            }
            // Not cached — fetch the focused status itself before rendering,
            // rather than showing a thread with a hole in the middle.
            client_->status(network::Endpoint::statuses::fetch(statusId))
                .then(this, [this, ancestors, descendants](
                                const network::Result<models::Status>& s) {
                    if (!s) {
                        thread_->setError(s.error().toString());
                        return;
                    }
                    thread_->setThread(*s, ancestors, descendants);
                    thread_->setLoading(false);
                });
        });
}

void SessionController::closeThread()
{
    if (thread_ != nullptr) {
        thread_->clear();
    }
}

void SessionController::toggleFavourite(int row)
{
    const QString id = model_->statusIdAt(row);
    const bool nowOn = !model_->isFavouritedAt(row);
    model_->toggleFavourite(row);          // optimistic
    if (repo_) {
        repo_->setInteraction(accountId_, id, QStringLiteral("favourited"), nowOn,
                              nowOn ? 1 : -1);
    }
    if (!signedIn()) {
        // Reading anonymously: the action cannot reach the server, so it is
        // rolled straight back rather than left looking as if it stuck.
        model_->toggleFavourite(row);
        setState(State::Connected, tr("Sign in to favourite posts."));
        return;
    }
    client_->send(network::Endpoint::statuses::favourite(id, nowOn))
        .then(this, [this, row, nowOn](const network::Result<network::Response>& r) {
            if (!r) {
                model_->toggleFavourite(row);   // revert and explain
                setState(State::Connected,
                         tr("Couldn't %1: %2")
                             .arg(nowOn ? tr("favourite") : tr("unfavourite"),
                                  r.error().serverMessage.isEmpty()
                                      ? r.error().toString()
                                      : r.error().serverMessage));
            }
        });
}

void SessionController::toggleReblog(int row)
{
    const QString id = model_->statusIdAt(row);
    const bool nowOn = !model_->isRebloggedAt(row);
    model_->toggleReblog(row);
    if (repo_) {
        repo_->setInteraction(accountId_, id, QStringLiteral("reblogged"), nowOn,
                              nowOn ? 1 : -1);
    }
    if (!signedIn()) {
        model_->toggleReblog(row);
        setState(State::Connected, tr("Sign in to boost posts."));
        return;
    }
    client_->send(network::Endpoint::statuses::reblog(id, nowOn))
        .then(this, [this, row](const network::Result<network::Response>& r) {
            if (!r) {
                model_->toggleReblog(row);
                setState(State::Connected,
                         tr("Couldn't boost: %1").arg(r.error().serverMessage.isEmpty()
                                                          ? r.error().toString()
                                                          : r.error().serverMessage));
            }
        });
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

void SessionController::replyToRow(int row)
{
    if (composer_ == nullptr) {
        return;
    }
    const QString id = model_->statusIdAt(row);
    if (id.isEmpty() || !repo_) {
        return;
    }
    const auto status = repo_->status(accountId_, id);
    if (!status) {
        return;
    }
    const QString excerpt = html::Parser::parseStatus(*status).plain.left(140);
    composer_->replyTo(id, u'@' + status->account.acct, excerpt,
                       status->visibilityRaw.isEmpty() ? QStringLiteral("public")
                                                       : status->visibilityRaw);
}

// ---- Routing. 05 §5. ------------------------------------------------------

void SessionController::activateLink(const QString& href, const QString& kind)
{
    // The parser resolved the target at parse time, so nothing is re-parsed
    // here — 01 §3. The shell passes the kind it was given.
    if (kind == QLatin1String("mention")) {
        profile_.openHandle(href);
        return;
    }
    if (kind == QLatin1String("hashtag")) {
        openHashtag(href);
        return;
    }
    // A plain URL is the operating system's business, and opening it here
    // would need QDesktopServices in a library that must not depend on it.
    Q_EMIT toast(tr("Opening %1").arg(href));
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
    if (!translationAvailable() || statusId.isEmpty() || !repo_) {
        return;
    }
    const auto status = repo_->status(accountId_, statusId);
    if (!status) {
        return;
    }
    const QString target = intelligence::TranslationService::targetLanguageFor(
        status->displayed().language,
        intelligence::TranslationService::systemPreferredLanguages(), capabilities_);
    if (target.isEmpty()) {
        // 10 §4 — a pair the server does not offer means the action is
        // absent, so reaching here at all is a UI bug rather than a failure
        // to report to the person.
        return;
    }
    translation_->translate(statusId, status->displayed().language, target);
}

void SessionController::undoTranslation(const QString& statusId)
{
    translation_->forget(statusId);
}

// ---- Safety and polls -----------------------------------------------------

void SessionController::reportRow(int row)
{
    const QString id = model_->statusIdAt(row);
    if (id.isEmpty() || !repo_) {
        return;
    }
    const auto status = repo_->status(accountId_, id);
    if (!status) {
        return;
    }
    const models::Account& author = status->displayed().account;
    // The reported post travels with the report: a moderator needs to see
    // what was reported, not just who.
    moderation_.beginReport(author.id, u'@' + author.acct, {status->displayed().id});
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
            // A vote changes the poll on a status already in the cache, so
            // the timeline is re-read rather than patched in two places.
            fetch(true);
        });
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
