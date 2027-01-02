// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SessionController.h"

#include "aloha/ui/CachedEntries.h"

#include "aloha/network/NetworkManager.h"
#include "aloha/ui/RouteResolver.h"
#include "aloha/ui/ImageCache.h"
#include "aloha/ui/EventCalendar.h"
#include <QImage>
#include <QDir>
#include <QFileInfo>
#include <QSqlQuery>
#include <QFile>
#include <QQmlEngine>
#include "aloha/ui/ApiCall.h"
#include "aloha/ui/ForYou.h"

#include "aloha/design/DesignTokens.h"
#include "aloha/html/Parser.h"
#include "aloha/html/LinkSafety.h"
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

namespace {

/// How many posts a page of My Feed is asked for with, and how many cached
/// ones the list starts with.
constexpr int kPage = 40;
constexpr int kShownAtFirst = 200;

}  // namespace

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
    openStore();
    if (storeAvailable_) {
        repo_ = std::make_unique<store::TimelineRepository>(*db_);
        drafts_ = std::make_unique<store::DraftRepository>(*db_);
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
    signInFlow_ = new SignInController(client_->networkAccessManager(), this);
    // Beside the cache, or nowhere when that is in memory only.
    const QFileInfo cache(store::Database::defaultFilePath());
    serverFinder_ = new ServerFinder(
        client_->networkAccessManager(),
        cache.isAbsolute() ? cache.dir().filePath(QStringLiteral("servers.json")) : QString(), this);
    posting_ = new PostingAccounts(accounts_.get(), client_->networkAccessManager(), this);
    connect(posting_, &PostingAccounts::authenticationFailed, this, [this](const QString& id) {
        if (id == account_.id) {
            handleAuthenticationFailure();
        } else if (accounts_) {
            // Marked, not signed out: it is tried once more when shown.
            accounts_->setNeedsReauthentication(id, true);
        }
    });
    streaming_ = new network::StreamingClient(this);
    translation_ = new intelligence::ServerTranslationService(client_, this);
    settings_ = new SettingsController(tokens_, this);
    breakReminder_ = new BreakReminderClock(this);
    breakReminderPreference_ = new BreakReminderPreference(nullptr, this);
    // A new choice applies to the running clock at once: it keeps what it
    // has counted, a lower limit already passed brings the reminder up, and
    // Off takes it down.
    connect(breakReminderPreference_, &BreakReminderPreference::minutesChanged,
            breakReminder_, [this] {
                breakReminder_->setLimitMinutes(breakReminderPreference_->minutes());
            });
    settings_->setStreamingClient(streaming_);
    settings_->setTranslationService(translation_);
    // G81 [NC] — "Show the numbers" is the person's on a Nextcloud server,
    // in every app: written there when changed here.
    connect(settings_, &SettingsController::showCountsEdited,
            this, &SessionController::editCountsPreference);

    if (notifications_ != nullptr) {
        // "Alice and 3 others" is a number too.
        const auto follow = [this] { notifications_->setShowCounts(settings_->showCounts()); };
        connect(settings_, &SettingsController::appearanceChanged, this, follow);
        follow();
    }

    connectSync();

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
        connect(thread_, &ThreadModel::loadingChanged, this,
                &SessionController::actionsChanged);
    }
    // Another feed, or the same one read anew: nothing is selected in it.
    connect(this, &SessionController::sourceChanged, this, [this] { selectPost({}); });
    if (model_ != nullptr) {
        connect(model_, &QAbstractItemModel::modelReset, this, [this] { selectPost({}); });
    }
    connect(&profile_, &ProfileController::changed, this,
            &SessionController::actionsChanged);
    connect(&saved_, &EndpointFeed::stateChanged, this,
            &SessionController::actionsChanged);

    profile_.setClient(client_);
    announcements_.setClient(client_);
    connect(&announcements_, &AnnouncementsModel::failed, this, &SessionController::toast);
    search_.setClient(client_);
    moderation_.setClient(client_);
    saved_.setClient(client_);
    pinned_.setClient(client_);
    connect(&backup_, &AccountBackup::failed, this, &SessionController::toast);
    pages_.forYou()->setModel(model_);
    connect(&pages_, &ServerPages::message, this, &SessionController::toast);
    connect(&pages_, &ServerPages::feedRequested, this,
            [this](const network::Endpoint& endpoint, const QString& title, const QString& subtitle) {
                saved_.show(endpoint, title, subtitle);
            });
    connect(&pages_, &ServerPages::postAmended, this, &SessionController::amendPost);
    // Not at once: the page that asked is still being answered.
    connect(&pages_, &ServerPages::accountDeleted, this, [this](const QString& id) {
        removeAccount(id);
        Q_EMIT toast(tr("The account is deleted."));
    }, Qt::QueuedConnection);
    connect(&pages_, &ServerPages::ownProfileChanged, this, [this] {
        if (profile_.isSelf()) {
            profile_.reload();
        }
    });
    conversations_.setClient(client_);
    lists_.setClient(client_);
    filters_.setClient(client_);
    nextcloud_ = new NextcloudConnection(client_->networkAccessManager(), this);
    nextcloud_->setUrlOpener([this](const QUrl& url) { openExternal_(url); });
    nextcloud_->setOpenDraft([this] {
        return composer_ != nullptr && composer_->hasContent() ? composer_->draftId() : QString();
    });
    connect(nextcloud_, &NextcloudConnection::changed, this, &SessionController::passNextcloudLogin);
    connect(nextcloud_, &NextcloudConnection::message, this, &SessionController::toast);
    notificationPolicy_.setClient(client_);
    // G70 — a message sent from the chat shows in the inbox at once.
    connect(&chat_, &ChatController::sent, &conversations_, &ConversationsModel::refresh);
    connect(&notificationPolicy_, &NotificationPolicyController::accepted, this,
            [this] { refreshNotifications(); });
    // G93 — blocked or muted along with a report: their posts leave every
    // list, as after a block or mute from a menu.
    connect(&moderation_, &ModerationController::accountModerated, this,
            [this](const QString& kind, const QString& accountId) {
                for (TimelineModel* m : timelineModels()) {
                    m->removeAuthor(accountId);
                }
                if (repo_) {
                    repo_->removeStatusesByAuthor(accountId_, accountId);
                }
                Q_EMIT toast(kind == QLatin1String("block") ? tr("Reported and blocked")
                                                            : tr("Reported and muted"));
            });
    // G78 — every list wears the person's filters, as soon as they change.
    connect(&filters_, &FiltersController::changed, this, [this] {
        for (TimelineModel* m : timelineModels()) {
            m->setFilters(filters_.list());
        }
        if (notifications_ != nullptr) {
            notifications_->setFilters(filters_.list());
        }
    });
    connect(&filters_, &FiltersController::message, this, &SessionController::toast);
    connect(&stories_, &StoriesController::message, this, &SessionController::toast);
    editHistory_.setClient(client_);
    interactions_.setClient(client_);
    followRequests_.setClient(client_);
    followRequests_.setResolvesRelationships(false);
    connect(&followRequests_, &AccountListModel::countChanged, this,
            &SessionController::followRequestsChanged);

    connect(&profile_, &ProfileController::actionFailed, this,
            &SessionController::toast);
    connect(&profile_, &ProfileController::actionDone, this, &SessionController::toast);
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
                if (composer_ != nullptr && signedIn()) {
                    composer_->compose(handle + u' ');
                }
            });

    if (composer_ != nullptr) {
        composer_->setAccounts(posting_);
        connect(composer_, &ComposerController::scheduledPostCreated, this,
                [this](const QString&, const QDateTime& when) {
                    Q_EMIT toast(tr("Scheduled for %1.")
                                     .arg(QLocale().toString(
                                         when, QLocale::ShortFormat)));
                });
    }

    // G06 — a sign-in finishing, whichever account it was for.
    connect(signInFlow_, &SignInController::succeeded, this, &SessionController::adoptSignIn);
    connect(signInFlow_, &SignInController::readyToLook, this, &SessionController::lookAround);
    connect(&gettingStarted_, &GettingStartedController::actionFailed, this, &SessionController::toast);
    connect(&gettingStarted_, &GettingStartedController::followsChanged, this, [this] {
        refreshFollowedTags();
        refresh();
    });
    // The break reminder waits, and the banner's button says "Waiting…",
    // while the browser is out.
    connect(signInFlow_, &SignInController::changed, this, [this] {
        const bool now = signingIn();
        if (now != signingInShown_) {
            signingInShown_ = now;
            Q_EMIT stateChanged();
        }
    });
    // G04 — the account list follows the repository.
    if (accounts_) {
        connect(accounts_.get(), &store::AccountRepository::accountsChanged, this,
                [this] { accountsModel_.reload(accounts_.get()); });
        accountsModel_.reload(accounts_.get());
    }
    // G58 — a saved profile is the account's name and picture everywhere.
    profileEditor_.setClient(client_);
    connect(&profileEditor_, &ProfileEditor::saved, this, [this](const models::Account& me) {
        account_.displayName = me.bestName();
        account_.avatarUrl = me.avatar ? me.avatar->toString() : QString();
        if (accounts_ && !account_.id.isEmpty()) {
            accounts_->upsert(account_);
        }
        if (profile_.isSelf()) {
            profile_.reload();
        }
        Q_EMIT stateChanged();
    });

    for (const models::FeedMode mode :
         {models::FeedMode::Photos, models::FeedMode::Video,
          models::FeedMode::Shorts, models::FeedMode::Audio,
          models::FeedMode::News}) {
        auto* feed = new FeedController(mode, client_, this);
        feeds_.insert(mode, feed);
        // G12 — a mode's source is remembered per account, as chosen.
        connect(feed, &FeedController::sourceChosen, this, [this, mode](const QString& source) {
            settings_->setFeedSource(models::feedModeToString(mode), source);
        });
    }

    // G16 — Show boosts / Show replies apply at once; G83 changes which
    // View menu items do anything.
    connect(settings_, &SettingsController::postingChanged, this, [this] {
        passPostingAccount();
    });
    connect(settings_, &SettingsController::feedsChanged, this, [this] {
        loadFromCache();
        Q_EMIT actionsChanged();
    });
    // G15 — the read marker is sent a few seconds after scrolling settles,
    // and at once when the app goes to the background.
    markerTimer_.setSingleShot(true);
    connect(&markerTimer_, &QTimer::timeout, this, &SessionController::sendHomeMarker);
    if (auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(gui, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state != Qt::ApplicationActive) {
                        flushMarkers();
                    }
                });
    }

    if (composer_ != nullptr) {
        // A new post goes at the head of the timeline it was written in,
        // without waiting for the next refresh.
        connect(composer_, &ComposerController::posted, this,
                [this](const QString&) {
                    if (!composer_->authorIsShown()) {
                        Q_EMIT toast(tr("Posted as %1").arg(
                            u'@' + composer_->author().value(QStringLiteral("handle")).toString()));
                    } else if (!rankedSource()) {
                        fetch(true);
                    }
                });
        // G45 — an edit replaces the post wherever it is shown; a redraft's
        // original leaves every list.
        connect(composer_, &ComposerController::edited, this,
                [this](const QString&, const QJsonObject& json) {
                    if (const auto status = models::Status::fromJson(json);
                        status && composer_->authorIsShown()) {
                        adoptFreshStatus(*status);
                    }
                    Q_EMIT toast(tr("Post updated"));
                });
        connect(composer_, &ComposerController::redrafted, this,
                &SessionController::removeEverywhere);
        connect(composer_, &ComposerController::notice, this, &SessionController::toast);
        connect(composer_, &ComposerController::queued, this, [this] {
            Q_EMIT toast(tr("You're offline. The post will be sent when you're back online."));
        });
        connect(composer_, &ComposerController::sentElsewhere, this, [this](const QString& id) {
            if (id == account_.id) {
                fetch(true);
            }
        });
        connect(composer_, &ComposerController::held, this, &SessionController::toast);
        connect(composer_, &ComposerController::outboxSent, this,
                [this](int count, const QString& accountId) {
            if (accountId == account_.id) {
                fetch(true);
            }
            Q_EMIT toast(tr("%n waiting post(s) sent.", nullptr, count));
        });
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
        // An expired account's modes keep their cache and fetch nothing:
        // asked now, they would read the public timeline as a guest.
        feed->configure(capabilities_, repo_.get(), accountId_, signedIn() || expired_,
                        settings_->feedSource(models::feedModeToString(feed->mode())),
                        expired_);
    }
}

QVariantList SessionController::sourceChoices() const
{
    // An expired sign-in shows its cached My Feed and fetches nothing, so
    // there is nothing to switch to until it signs in again.
    if (expired_ || !connected()) {
        return {};
    }
    return FeedController::sourceChoicesFor(capabilities_, signedIn());
}

void SessionController::applySource(const QString& source)
{
    const bool changed = source_ != source;
    source_ = source;
    timelineKey_ = FeedController::sourceKey(source);
    model_->setCaughtUpId(source_ == QLatin1String("home") ? caughtUpId_ : QString());
    if (changed) {
        Q_EMIT sourceChanged();
    }
}

void SessionController::resetTimelineState()
{
    ++fetchGeneration_;
    fetching_ = false;
    headQueued_ = false;
    homeContinuous_ = false;
    timelineExhausted_ = false;
    olderCursor_.clear();
    olderFailed_.invalidate();
    held_.clear();
    shownLimit_ = kShownAtFirst;
    fillingGap_.clear();
    offline_ = false;
    markerTimer_.stop();
    homeMarker_.clear();
    pendingHomeMarker_.clear();
    markersAvailable_ = true;
    markersLoaded_ = false;
    caughtUpSettled_ = false;
    caughtUpId_.clear();
    model_->setCaughtUpId({});
    notificationsMarker_.clear();
    unreadCountAvailable_ = true;
    notificationsLoading_ = false;
    notificationsExhausted_ = false;
    notificationsFilterLoaded_.clear();
    notificationsError_.clear();
    ++notificationsGeneration_;
    ++notificationsListGeneration_;
    notificationsSoon_.stop();
    if (notifications_ != nullptr) {
        notifications_->setReadMarker({});
    }
    announcements_.clear();
    Q_EMIT newPostsChanged();
    Q_EMIT timelineStateChanged();
    Q_EMIT notificationsStateChanged();
}

void SessionController::rewireForAccount()
{
    // Everything that holds per-account state is pointed at the new account
    // here, in one place. A service missed in one of the three call sites
    // that used to do this by hand is a service still talking to the
    // previous server.
    //
    // Settings first: the feeds' and My Feed's sources are remembered there,
    // per account.
    settings_->setAccountId(accountId_);
    settings_->setCapabilities(capabilities_);
    resetTimelineState();
    applySource(FeedController::resolveSource(capabilities_, signedIn() || expired_,
                                              settings_->feedSource(QStringLiteral("home"))));
    configureFeeds();
    moderation_.setServerRules(serverRules_);
    profile_.setRepository(repo_.get(), accountId_);
    profile_.setSelfAccountId(account_.serverAccountId);
    profile_.setCapabilities(capabilities_, signedIn());
    profile_.setHomeHost(account_.instanceHost);
    // Backups are Nextcloud Social's; elsewhere nothing is asked.
    backup_.setClient(signedIn() && capabilities_.isNextcloudSocial() ? client_ : nullptr);
    pages_.setAccount(signedIn() && capabilities_.isNextcloudSocial() ? client_ : nullptr, accountId_,
                      account_.handle.section(u'@', 0, 0));
    countsConfirmed_ = settings_->showCountsPreference();
    countsPreferenceReady_ = false;
    countsLocalOnly_ = false;
    countsWriting_ = false;
    countsDesired_.reset();
    ++countsEdit_;
    resetStatusCounts(false);
    // A quick account switch or exit may happen before the final choice
    // reaches the server. Reconcile only that account's pending intent on its
    // next visit, using its own bearer; never send it through another account.
    if (signedIn() && capabilities_.isNextcloudSocial() && QSettings().contains(countsPendingKey())) {
        const bool pending = QSettings().value(countsPendingKey()).toBool();
        countsDesired_ = pending;
        settings_->setShowCounts(pending);
        writeCountsPreference();
    } else {
        pullCountsPreference();
    }
    gettingStarted_.setAccount(client_, signedIn() ? accountId_ : QString(),
                               capabilities_.isNextcloudSocial());
    refreshRole();
    profile_.close();
    profileEditor_.close();
    timelineError_.clear();
    search_.setAccount(accountId_, signedIn());
    saved_.close();
    pinned_.close();
    conversations_.clear();
    lists_.clear();
    editHistory_.clear();
    interactions_.clear();
    followRequests_.clear();
    newestRequestNote_.clear();
    if (signedIn()) {
        lists_.refresh();
        refreshFollowRequests();
    }
    if (composer_ != nullptr) {
        composer_->setDrafts(drafts_.get(), account_.id);
        passPostingAccount();
        chat_.setClient(postingClient_, account_.id, signedIn() ? account_.serverAccountId : QString());
        stories_.configure(postingClient_, postingUploader_, signedIn() && capabilities_.stories,
                           account_.serverAccountId);
        // The Nextcloud a Social account lives on is where it is suggested.
        nextcloud_->setAccount(signedIn() ? accountId_ : QString(), apiBase_, drafts_.get());
        if (signedIn()) {
            filters_.refresh();
            notificationPolicy_.refresh();
            conversations_.refresh();
        } else {
            filters_.clear();
            notificationPolicy_.clear();
        }
        refreshFollowedTags();
        // G82 — the server's posting preferences, where the person has not
        // chosen their own here.
        if (signedIn() && client_ != nullptr) {
            client_->send(network::Endpoint::instance::preferences())
                .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
                    if (!r) {
                        return;
                    }
                    const QJsonObject p = r->object();
                    settings_->adoptServerPreferences(
                        p.value(u"posting:default:visibility").toString(),
                        p.value(u"posting:default:language").toString(),
                        p.value(u"posting:default:sensitive").toBool());
                }));
        }
        if (signedIn() && !offline_) {
            composer_->sendOutbox();
        }
    }
    translation_->setCapabilities(capabilities_);
    // The limit is the account's own choice; switching account switches it.
    // Reading anonymously never counts, because nobody is signed in.
    breakReminderPreference_->setAccount(accountId_, signedIn() ? client_ : nullptr);
    breakReminder_->setLimitMinutes(breakReminderPreference_->minutes());
    breakReminder_->setSignedIn(signedIn());

    // 08 §2 — the socket is only opened where a URL was advertised. Against
    // Nextcloud Social this does nothing at all, which is the point: no
    // request, no timer, no log line per minute.
    streaming_->configure(capabilities_, token_, apiBase_);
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
        // "user" carries the notifications too; subscribed to both, each
        // came twice.
        streaming_->start();
        streaming_->subscribe(network::StreamingClient::Stream::User);
    }
    scheduler_.setInterval(settings_->pollIntervalSeconds());
    scheduler_.setStreaming(streaming_->connected());
    scheduler_.start();
}

void SessionController::stopSync()
{
    scheduler_.stop();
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
    // The web app's words: "My Feed" for the home timeline, "Local" and
    // "Global" for the server's and the federated one.
    if (source_ == QLatin1String("home")) {
        return tr("My Feed");
    }
    if (source_ == QLatin1String("interests")) {
        return tr("For you");
    }
    return source_ == QLatin1String("local") ? tr("Local") : tr("Global");
}

QNetworkAccessManager* SessionController::networkAccessManager() const
{
    return client_->networkAccessManager();
}

QString SessionController::credentialStore() const
{
    return platform::CredentialStore::instance().describe();
}

void SessionController::adoptAccount(const store::StoredAccount& stored, const QString& token,
                                     const network::ClientRegistration& registration)
{
    store::StoredAccount row = stored;
    // A fresh sign-in is the answer to an expired one; the row upserted
    // below carries needs_reauthentication = false.
    row.needsReauthentication = false;
    if (accounts_) {
        // The same identity signing in again updates its row (by handle),
        // keeping its id, its cache and its settings.
        if (const auto existing = accounts_->byHandle(row.instanceHost, row.handle)) {
            row.id = existing->id;
            row.sortIndex = existing->sortIndex;
        } else {
            // A new account goes to the end of the list.
            int last = -1;
            for (const store::StoredAccount& a : accounts_->all()) {
                last = std::max(last, a.sortIndex);
            }
            row.sortIndex = last + 1;
        }
        row.id = accounts_->upsert(row);
    }
    if (!row.id.isEmpty()) {
        if (registration.isValid()) {
            platform::CredentialStore::instance().store(
                QString::fromLatin1(platform::CredentialStore::kClientService), row.id,
                QString::fromUtf8(QJsonDocument(registration.toJson()).toJson(QJsonDocument::Compact)));
        }
        if (!platform::CredentialStore::instance().store(
                QString::fromLatin1(platform::CredentialStore::kTokenService), row.id, token)) {
            Q_EMIT toast(tr("Your sign-in couldn't be saved in %1. You will be asked again "
                            "the next time Aloha Social starts.").arg(credentialStore()));
        }
        if (accounts_) {
            if (const auto fresh = accounts_->byId(row.id)) {
                row = *fresh;
            }
        }
    }
    activate(row, token);
}

void SessionController::adoptSignIn(const SignInResult& result)
{
    store::StoredAccount stored;
    stored.instanceHost    = result.apiBase.host();
    stored.apiBase         = result.apiBase;
    stored.handle          = result.account.handleWithHost(result.apiBase.host());
    stored.displayName     = result.account.bestName();
    stored.avatarUrl       = result.account.avatar ? result.account.avatar->toString() : QString();
    stored.serverAccountId = result.account.id;
    stored.capabilities    = result.capabilities;
    serverRules_ = result.rules;
    adoptAccount(stored, result.token, result.registration);
    // The server's own name, as its card showed it.
    if (!result.serverTitle.isEmpty()) {
        serverName_ = result.serverTitle;
        Q_EMIT stateChanged();
    }
}

void SessionController::restoreLastAccount()
{
    if (!accounts_) {
        return;
    }
    const QString lastId =
        QSettings().value(QStringLiteral("session/lastAccountId")).toString();
    std::optional<store::StoredAccount> stored;
    if (!lastId.isEmpty()) {
        stored = accounts_->byId(lastId);
    }
    // 03 §6 — the last one shown, or else the first in the list.
    if (!stored || !stored->isValid()) {
        const auto all = accounts_->all();
        if (all.isEmpty()) {
            return;
        }
        stored = all.first();
    }
    activate(*stored);
}

void SessionController::leaveAccount()
{
    Q_EMIT leavingAccount();
    client_->setNextcloudLogin({}, {});
    // A read marker waiting to be sent goes while the sign-in still works.
    flushMarkers();
    stopSync();
    // From here on every answer still on its way belongs to nobody.
    ++accountVisit_;
    quickReplySending_ = false;
    openThreadId_.clear();
    if (thread_ != nullptr) {
        thread_->clear();
        thread_->setError({});
    }
    // The windows close; until they have, and if one does not, they hold
    // nothing of the account that left.
    for (const QPointer<ThreadModel>& window : std::as_const(windowThreads_)) {
        if (window != nullptr) {
            window->clear();
        }
    }
    catchUp_.setStatuses({});
    currentTag_.clear();
    followedTags_.clear();
    Q_EMIT tagsChanged();
    // What is on screen is the next account's cache or nothing: never the
    // previous account's posts under another name.
    model_->setStatuses({});
    for (FeedController* feed : std::as_const(feeds_)) {
        feed->clear();
    }
    if (notifications_ != nullptr) {
        notifications_->setNotifications({});
        notifications_->setUnread(0);
    }
    quotesRequested_.clear();
    ++linkLookup_;
    moderation_.leaveAccount();
    translation_->clearCache();
}

void SessionController::activate(const store::StoredAccount& stored,
                                 const std::optional<QString>& givenToken)
{
    const bool switching = !account_.id.isEmpty() && account_.id != stored.id;
    if (switching || connected()) {
        leaveAccount();
    }
    auto& credentials = platform::CredentialStore::instance();
    const auto token = givenToken ? givenToken
                                  : credentials.retrieve(
                                        QString::fromLatin1(platform::CredentialStore::kTokenService),
                                        stored.id);
    // A locked keyring or a dismissed prompt is not a sign-in that ended.
    // It is said, nothing is written down, and it is tried again.
    tokenUnreadable_ = !token && !givenToken && credentials.lastReadFailed();
    account_      = stored;
    accountId_    = stored.id.isEmpty() ? QStringLiteral("local-public") : stored.id;
    apiBase_      = stored.apiBase;
    serverName_   = stored.instanceHost;
    capabilities_ = stored.capabilities;
    attempted_.clear();
    client_->setApiBase(stored.apiBase);
    if (!stored.id.isEmpty()) {
        QSettings().setValue(QStringLiteral("session/lastAccountId"), stored.id);
    }
    accountsModel_.setActiveId(stored.id);

    // An account marked expired whose token is still there is tried once
    // more: only the server's own 401 takes the token away.
    if (!token || token->isEmpty()) {
        // The row survives with its cache intact and is marked, rather than
        // being deleted — 03 §6. Its posts stay on screen and the shell
        // offers to sign in again.
        token_.clear();
        client_->setAccessToken({});
        if (accounts_ && !tokenUnreadable_ && !stored.needsReauthentication && !stored.id.isEmpty()) {
            accounts_->setNeedsReauthentication(stored.id, true);
        }
        account_.needsReauthentication = true;
        expired_ = true;
        setState(State::Connected, tokenUnreadable_
                                       ? tr("Your sign-in couldn't be read from %1").arg(credentialStore())
                                       : tr("Your sign-in has expired"));
        rewireForAccount();
        loadFromCache();
        Q_EMIT accountSwitched();
        return;
    }
    token_   = *token;
    expired_ = false;
    if (stored.needsReauthentication && accounts_) {
        accounts_->setNeedsReauthentication(stored.id, false);
        account_.needsReauthentication = false;
    }
    client_->setAccessToken(*token);

    setState(State::Connected, tr("Signed in as %1").arg(stored.handle));
    rewireForAccount();
    loadFromCache();
    loadMarkers();
    fetch(true);
    refreshNotifications();
    conversations_.refresh();
    announcements_.refresh();
    refreshInstance();
    Q_EMIT accountSwitched();
}

void SessionController::switchAccount(const QString& localId)
{
    if (!accounts_ || localId.isEmpty() || localId == account_.id) {
        return;
    }
    if (const auto stored = accounts_->byId(localId)) {
        activate(*stored);
    }
}

void SessionController::switchToAccountAt(int row)
{
    switchAccount(accountsModel_.idAt(row));
}

void SessionController::requestRemoveAccount(const QString& localId)
{
    const QString id = localId.isEmpty() ? account_.id : localId;
    if (!accounts_ || id.isEmpty()) {
        return;
    }
    if (const auto stored = accounts_->byId(id)) {
        Q_EMIT removeAccountConfirmationRequested(id, u'@' + stored->handle);
    }
}

void SessionController::removeAccount(const QString& localId)
{
    const QString id = localId.isEmpty() ? account_.id : localId;
    if (id.isEmpty()) {
        return;
    }
    const bool current = id == account_.id;
    if (current) {
        flushMarkers();
    }
    store::StoredAccount gone = current ? account_ : store::StoredAccount{};
    if (!current && accounts_) {
        if (const auto row = accounts_->byId(id)) {
            gone = *row;
        }
    }
    const QString token = current ? token_
                                  : platform::CredentialStore::instance()
                                        .retrieve(QString::fromLatin1(
                                                      platform::CredentialStore::kTokenService),
                                                  id)
                                        .value_or(QString());
    // The Nextcloud app password reaches Files, Talk and the rest of that
    // Nextcloud: revoked there too, before the credentials go (as the Apple
    // app does since AlohaSocial/Apple#71).
    if (nextcloud_ != nullptr) {
        nextcloud_->forgetAccount(id);
    }
    if (composer_ != nullptr) {
        composer_->forgetAccount(id);
    }
    chat_.forgetAccount(id);
    posting_->forget(id);
    // 03 §4 — every local trace: the token, the rows and the cache (the
    // tables cascade from the account's row), and its settings. The picture
    // cache is shared by every account and holds private posts' and direct
    // messages' pictures, so it goes as a whole (docs/11 §2).
    ImageCacheFactory::clear();
    platform::CredentialStore::instance().remove(
        QString::fromLatin1(platform::CredentialStore::kTokenService), id);
    if (accounts_) {
        accounts_->remove(id);
    }
    QSettings().remove(QStringLiteral("accounts/%1").arg(id));
    if (QSettings().value(QStringLiteral("session/lastAccountId")).toString() == id) {
        QSettings().remove(QStringLiteral("session/lastAccountId"));
    }
    // Revoked on its server too, so a copy that leaked anywhere stops
    // working. Sent without a bearer; a failure does not block signing out.
    if (!token.isEmpty() && gone.apiBase.isValid()) {
        revokeToken(gone.apiBase, id, gone.instanceHost, token);
    }
    if (!current) {
        return;
    }
    const auto rest = accounts_ ? accounts_->all() : QList<store::StoredAccount>{};
    account_ = {};
    token_.clear();
    if (!rest.isEmpty()) {
        activate(rest.first());
        Q_EMIT toast(tr("Signed out of %1").arg(u'@' + gone.handle));
        return;
    }
    showNoAccount();
}

void SessionController::showNoAccount()
{
    leaveAccount();
    account_ = {};
    token_.clear();
    expired_ = false;
    client_->setAccessToken({});
    client_->setApiBase({});
    apiBase_.clear();
    serverName_.clear();
    attempted_.clear();
    serverRules_.clear();
    capabilities_ = {};
    accountId_ = QStringLiteral("local-public");
    accountsModel_.setActiveId({});
    // The pages of Nextcloud Social and its backups were the account's.
    pages_.setAccount(nullptr, accountId_, {});
    backup_.setClient(nullptr);
    // A guest's settings and source from here on.
    settings_->setAccountId(accountId_);
    saved_.close();
    pinned_.close();
    conversations_.clear();
    lists_.clear();
    editHistory_.clear();
    interactions_.clear();
    followRequests_.clear();
    profile_.close();
    profileEditor_.close();
    search_.setAccount(accountId_, false);
    breakReminder_->setSignedIn(false);
    breakReminderPreference_->setAccount(accountId_, nullptr);
    passPostingAccount();
    resetTimelineState();
    applySource(FeedController::resolveSource(capabilities_, false,
                                              settings_->feedSource(QStringLiteral("home"))));
    configureFeeds();
    signInFlow_->begin(QStringLiteral("first"));
    setState(State::Idle, tr("Signed out"));
    Q_EMIT accountSwitched();
}

void SessionController::refreshInstance()
{
    const QString accountId = account_.id;
    const QUrl base = apiBase_;
    // Existing accounts were saved before only_short was supported. Refresh
    // this capability at login without requiring the person to sign in again.
    network::Endpoint config;
    config.path = QStringLiteral("api/v2/config");
    client_->send(config).then(this, [this, accountId, base](const network::Result<network::Response>& r) {
        if (accountId.isEmpty() || account_.id != accountId || apiBase_ != base || !signedIn()) {
            return;
        }
        if (!r && r.error().httpStatus != 404) {
            return; // transient errors do not erase a known capability
        }
        const bool available = r && models::ServerCapabilities::advertisesShortFilter(r->object());
        if (available == capabilities_.onlyShortFilter) {
            return;
        }
        capabilities_.onlyShortFilter = available;
        account_.capabilities = capabilities_;
        if (accounts_) {
            accounts_->upsert(account_);
        }
        auto* shortsFeed = feed(models::FeedMode::Shorts);
        shortsFeed->configure(capabilities_, repo_.get(), accountId_, signedIn(),
                              settings_->feedSource(QStringLiteral("shorts")), expired_);
    });
    client_->instance().then(this, [this, accountId](
                                       const network::Result<models::Instance>& r) {
        // A failed refresh keeps the stored value; an answer for an account
        // that has since been switched away from is not this account's.
        if (!r || accountId.isEmpty() || account_.id != accountId) {
            return;
        }
        // 11 §2 — the server's rules, for the report sheet.
        serverRules_.clear();
        for (const models::InstanceRule& rule : r->rules) {
            serverRules_.append(QVariantMap{{QStringLiteral("id"), rule.id},
                                            {QStringLiteral("text"), rule.text},
                                            {QStringLiteral("hint"), rule.hint}});
        }
        moderation_.setServerRules(serverRules_);
        // G12 — who may read Local and Global is the administrator's to
        // change, so a restored account re-reads it rather than trusting
        // what it was signed in with.
        const bool feedsChanged = capabilities_.localFeedAccess != r->localFeedAccess
                               || capabilities_.remoteFeedAccess != r->remoteFeedAccess;
        if (!feedsChanged) {
            return;
        }
        capabilities_.localFeedAccess = r->localFeedAccess;
        capabilities_.remoteFeedAccess = r->remoteFeedAccess;
        account_.capabilities = capabilities_;
        if (accounts_) {
            accounts_->upsert(account_);
        }
        configureFeeds();
        if (!FeedController::sourceAvailable(capabilities_, source_, signedIn())) {
            setSource(FeedController::resolveSource(capabilities_, signedIn(), {}));
        }
        Q_EMIT stateChanged();
    });
}

bool SessionController::signingIn() const
{
    return state_ == State::SigningIn
        || signInFlow_->phase() == SignInController::Phase::Authorising;
}

void SessionController::signIn()
{
    if (expired_) {
        signInAgain(account_.id);
        return;
    }
    if (apiBase_.isEmpty()) {
        signInFlow_->begin(hasAccount() ? QStringLiteral("add") : QStringLiteral("first"));
    } else {
        // A guest reading a server signs in to that server.
        signInFlow_->beginAt(QStringLiteral("first"), {}, apiBase_);
    }
    Q_EMIT signInRequested();
}

void SessionController::signInAgain(const QString& localId)
{
    const QString id = localId.isEmpty() ? account_.id : localId;
    if (!accounts_ || id.isEmpty()) {
        return;
    }
    const auto stored = accounts_->byId(id);
    if (!stored) {
        return;
    }
    if (id == account_.id && tokenUnreadable_) {
        // The keyring may be open by now, and then there is nothing to do.
        activate(*stored);
        if (signedIn()) {
            return;
        }
    }
    // Shown first, under its banner, so what follows is clearly its own.
    if (id != account_.id) {
        activate(*stored);
    }
    signInFlow_->beginAt(QStringLiteral("again"), u'@' + stored->handle, stored->apiBase);
    Q_EMIT signInRequested();
}

void SessionController::addAccount()
{
    signInFlow_->begin(hasAccount() ? QStringLiteral("add") : QStringLiteral("first"));
    Q_EMIT signInRequested();
}

void SessionController::lookAround()
{
    if (signInFlow_->phase() != SignInController::Phase::Found || hasAccount()) {
        return;
    }
    leaveAccount();
    apiBase_ = QUrl(signInFlow_->apiBase());
    serverName_ = signInFlow_->serverTitle();
    capabilities_ = signInFlow_->capabilities();
    serverRules_ = signInFlow_->rules();
    client_->setApiBase(apiBase_);
    client_->setAccessToken({});
    signInFlow_->begin(QStringLiteral("first"));
    setState(State::Connected, tr("Connected"));
    rewireForAccount();
    loadFromCache();
    fetch(true);
    Q_EMIT accountSwitched();
}

void SessionController::signOut()
{
    removeAccount(account_.id);
}

void SessionController::revokeToken(const QUrl& apiBase, const QString& accountId,
                                    const QString& instanceHost, const QString& token)
{
    // The registration this very token was issued to (a moderator's is its
    // own), or the server's shared one for a sign-in from before it was kept.
    auto& credentials = platform::CredentialStore::instance();
    const QString service = QString::fromLatin1(platform::CredentialStore::kClientService);
    auto stored = credentials.retrieve(service, accountId);
    if (stored) {
        credentials.remove(service, accountId);
    } else {
        stored = credentials.retrieve(service, instanceHost);
    }
    if (!stored) {
        return;   // no registration to revoke with
    }
    const network::ClientRegistration registration = network::ClientRegistration::fromJson(
        QJsonDocument::fromJson(stored->toUtf8()).object());
    if (!registration.isValid()) {
        return;
    }
    // Its own server, and no bearer: the account showing may be another.
    auto* client = new ApiClient(this);
    client->setNetworkAccessManager(client_->networkAccessManager());
    client->setApiBase(apiBase);
    client->send(Endpoint::oauth::revoke(registration.clientId,
                                         registration.clientSecret, token))
        .then(this, [client](const network::Result<network::Response>& r) {
            if (!r) {
                qCInfo(lcSession) << "token revocation failed:" << r.error().toString();
            }
            client->deleteLater();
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
                posting_->adopt(account_, token_);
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
    platform::CredentialStore::instance().remove(
        QString::fromLatin1(platform::CredentialStore::kTokenService), account_.id);
    if (accounts_ && !account_.id.isEmpty()) {
        accounts_->setNeedsReauthentication(account_.id, true);
    }
    stopSync();
    // The account, its row and its cache stay; only what would act as it
    // stops, until the person signs in again.
    breakReminder_->setSignedIn(false);
    search_.setAccount(accountId_, false);
    passPostingAccount();
    configureFeeds();
    setState(State::Connected, tr("Your sign-in has expired"));
}

SessionController::~SessionController()
{
    // The socket and the timer both outlive the QML that reads them unless
    // they are stopped here; a poll that fires during teardown reaches a
    // half-destroyed model.
    stopSync();
    maintenanceCancelled_ = true;
    if (maintenance_ != nullptr) {
        maintenance_->wait();
    }
    if (db_ != nullptr) {
        db_->setProblemHandler({});
    }
}

void SessionController::setState(State state, const QString& text)
{
    state_ = state;
    statusText_ = text;
    Q_EMIT stateChanged();
}

void SessionController::loadFromCache()
{
    loadFromCache(std::nullopt);
}

void SessionController::loadFromCache(const std::optional<QSet<QString>>& changed)
{
    if (!repo_) {
        return;   // memory-only: the model already holds what was fetched
    }
    // G16 — the model leaves out what Show boosts / Show replies turn off.
    TimelineModel::FeedFilter filter;
    filter.showBoosts = settings_->showBoosts();
    filter.showReplies = settings_->showReplies();
    filter.readerAccountId = account_.serverAccountId;
    model_->setFeedFilter(filter);

    // G14 — posts held behind the pill stay out until it is pressed.
    QList<store::TimelineRow> rows = repo_->rows(accountId_, timelineKey_, shownLimit_);
    if (!held_.isEmpty()) {
        const QSet<QString> held(held_.cbegin(), held_.cend());
        rows.removeIf([&held](const store::TimelineRow& row) {
            return !row.isGapMarker && held.contains(row.statusId);
        });
    }
    model_->setEntries(cachedEntries(*repo_, accountId_, *model_, rows, changed));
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
        client_->setAccessToken({});   // a server read as a guest gets nobody's token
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
        if (signedIn()) {
            announcements_.refresh();
        }
    }
}

void SessionController::loadOlder()
{
    if (state_ != State::Connected) {
        return;
    }
    // The cache may already hold older posts than the list shows (an earlier
    // visit read further): those first, without asking the server.
    if (repo_ && repo_->count(accountId_, timelineKey_) > shownLimit_) {
        shownLimit_ += kPage;
        loadFromCache(QSet<QString>{});
        return;
    }
    // The list asks with every pixel scrolled near its end. The end of the
    // timeline is the end, and a server that just failed gets a moment.
    if (timelineExhausted_ || (olderFailed_.isValid() && !olderFailed_.hasExpired(10000))) {
        return;
    }
    fetch(false);
}

void SessionController::fetch(bool atHead)
{
    // An expired account keeps showing its cached feed; fetching now would
    // read the public timeline into it.
    if (fetching_ || expired_) {
        return;
    }
    // G12 — My Feed's source: home, the server's own public timeline, or
    // the federated one.
    Endpoint endpoint = FeedController::sourceEndpoint(source_);
    const QString anchorOldest =
        repo_ ? repo_->oldestId(accountId_, timelineKey_) : QString();
    // "For you" answers a max_id with an empty page: it is paged by the
    // cursor of the page before, which a list from the cache does not have.
    const bool byCursor = !atHead && (rankedSource() || !olderCursor_.isEmpty());
    if (byCursor && olderCursor_.isEmpty()) {
        return;
    }
    fetching_ = true;
    Q_EMIT timelineStateChanged();

    // 08 §8 rule 1, G14 — the head is read cold, the newest page as it is
    // now, and joined to the cache only where the two share a post; a full
    // page that shares none leaves a gap row for the posts in between.
    // Older pages are max_id from the oldest cached entry.
    if (atHead) {
        endpoint.paged(kPage);
    } else {
        endpoint.paged(kPage, anchorOldest);
    }

    setState(State::Connected, atHead ? tr("Refreshing…") : tr("Loading older…"));

    const int generation = fetchGeneration_;
    const QString key = timelineKey_;
    // Asked for while the stream is up: what it has brought and will bring
    // follows on this page.
    const int epoch = streaming_->connected() ? streamEpoch_ : -1;
    auto reply = byCursor ? client_->statuses(olderCursor_) : client_->statuses(endpoint);
    reply.then(this, [this, atHead, generation, key, epoch](
                         const network::Result<network::Paginated<models::Status>>& r) {
        if (generation != fetchGeneration_) {
            return;   // another source or account since
        }
        fetching_ = false;
        Q_EMIT timelineStateChanged();
        const bool again = std::exchange(headQueued_, false);
        if (!r) {
            // 05 §11 — no reply at all is offline, which the list says over
            // what is cached; a reply that refused is said as it was.
            const bool transport = r.error().kind == network::ApiError::Kind::Transport;
            if (!atHead) {
                olderFailed_.start();
            }
            setOffline(transport);
            const QString why = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                  : r.error().serverMessage;
            timelineError_ = transport || r.error().httpStatus == 401
                                 ? QString()
                                 : tr("Couldn't refresh: %1").arg(why);
            Q_EMIT timelineStateChanged();
            setState(State::Connected, tr("Couldn't refresh: %1").arg(why));
            return;
        }
        setOffline(false);
        if (!timelineError_.isEmpty()) {
            timelineError_.clear();
            Q_EMIT timelineStateChanged();
        }
        // The server knows best whether there is more: a full page may come
        // out short where it left posts out.
        const bool mayHaveMore = r->next.has_value() || r->items.size() >= kPage;
        if (!repo_) {
            model_->setStatuses(r->items);
            return;
        }
        if (rankedSource()) {
            olderCursor_ = r->next.value_or(QUrl());
        }
        if (!atHead) {
            olderFailed_.invalidate();
            timelineExhausted_ = !mayHaveMore;
        } else if (rankedSource() || r->items.isEmpty()) {
            timelineExhausted_ = !mayHaveMore;
        }
        if (timelineExhausted_) {
            Q_EMIT timelineStateChanged();
        }
        const bool wasEmpty = repo_->newestId(accountId_, key).isEmpty();
        const bool home = key == QLatin1String("home");
        const bool meetsStream = atHead && home && epoch == streamEpoch_;
        const auto merged = repo_->merge(accountId_, key, r->items, atHead, mayHaveMore, false,
                                         meetsStream);
        if (meetsStream) {
            homeContinuous_ = true;
        }
        if (atHead) {
            // The ranked feed read anew is a new list: nothing to hold back.
            adoptNewPosts(merged.insertedIds, wasEmpty || rankedSource());
        } else {
            shownLimit_ += merged.inserted;
            // A page of which the server left everything out still names the
            // next one; asked for by the last post again, it would come back.
            if (!rankedSource()) {
                olderCursor_ = merged.inserted == 0 ? r->next.value_or(QUrl()) : QUrl();
            }
        }
        loadFromCache(idsIn(r->items));

        QString text = tr("%n post(s)", nullptr, model_->rowCount());
        if (r->decodeFailures > 0) {
            text += tr(" · %n skipped", nullptr, r->decodeFailures);
        }
        setState(State::Connected, text);
        if (again) {
            fetch(true);
        }
    });
}

void SessionController::setOffline(bool offline)
{
    if (offline_ != offline) {
        offline_ = offline;
        Q_EMIT timelineStateChanged();
        // G47 — back online: what waited in the outbox goes now.
        if (!offline_ && composer_ != nullptr && signedIn()) {
            composer_->sendOutbox();
        }
    }
}

void SessionController::adoptNewPosts(const QStringList& insertedIds, bool wasEmpty)
{
    // The list grows by what arrived, so its oldest rows are not pushed out
    // from under a reader. Back at the top, the long tail of a visit further
    // down is let go; it is still in the cache.
    if (readingAtTop_) {
        shownLimit_ = std::min(shownLimit_, kShownAtFirst);
    } else {
        shownLimit_ += static_cast<int>(insertedIds.size());
    }
    if (wasEmpty || insertedIds.isEmpty() || readingAtTop_ || !settings_->holdNewPosts()
        || !repo_) {
        return;
    }
    // Only what the reader would see counts: a boost hidden by Show boosts
    // is not a new post for them.
    TimelineModel::FeedFilter filter;
    filter.showBoosts = settings_->showBoosts();
    filter.showReplies = settings_->showReplies();
    filter.readerAccountId = account_.serverAccountId;
    QStringList held;
    const auto inserted = repo_->statusesById(accountId_, insertedIds);
    for (const QString& id : insertedIds) {
        const auto status = inserted.constFind(id);
        if (status != inserted.cend() && TimelineModel::passes(filter, *status)
            && !held_.contains(id)) {
            held.append(id);
        }
    }
    if (held.isEmpty()) {
        return;
    }
    held_ = held + held_;
    Q_EMIT newPostsChanged();
}

void SessionController::setReadingAtTop(bool atTop)
{
    if (readingAtTop_ != atTop) {
        readingAtTop_ = atTop;
        Q_EMIT newPostsChanged();
    }
}

void SessionController::showNewPosts()
{
    const bool had = !held_.isEmpty();
    held_.clear();
    if (had) {
        loadFromCache();
        Q_EMIT newPostsChanged();
    }
    Q_EMIT newPostsShown();
}

void SessionController::setSource(const QString& source)
{
    if (source == source_ || !FeedController::sourceAvailable(capabilities_, source, signedIn())) {
        return;
    }
    settings_->setFeedSource(QStringLiteral("home"), source);
    ++fetchGeneration_;
    fetching_ = false;
    headQueued_ = false;
    timelineExhausted_ = false;
    olderCursor_.clear();
    olderFailed_.invalidate();
    held_.clear();
    shownLimit_ = kShownAtFirst;
    fillingGap_.clear();
    applySource(source);
    // What this source cached last time shows at once, or nothing: never
    // another source's posts under this one's name.
    model_->setStatuses({});
    loadFromCache();
    Q_EMIT newPostsChanged();
    Q_EMIT timelineStateChanged();
    Q_EMIT stateChanged();
    if (connected()) {
        fetch(true);
    }
}

void SessionController::loadGap(const QString& gapId)
{
    if (!repo_ || !fillingGap_.isEmpty() || !connected() || expired_) {
        return;
    }
    const auto bounds = repo_->gapBounds(accountId_, timelineKey_, gapId);
    if (!bounds) {
        loadFromCache();   // gone already
        return;
    }
    fillingGap_ = gapId;
    Q_EMIT timelineStateChanged();

    // The page under the post above the gap, down to the post below it.
    Endpoint endpoint = FeedController::sourceEndpoint(source_);
    endpoint.paged(kPage, bounds->above, {}, bounds->below);
    const int generation = fetchGeneration_;
    const QString key = timelineKey_;
    client_->statuses(endpoint).then(this, [this, gapId, generation, key](
                                              const network::Result<
                                                  network::Paginated<models::Status>>& r) {
        if (generation != fetchGeneration_) {
            return;
        }
        fillingGap_.clear();
        Q_EMIT timelineStateChanged();
        if (!r) {
            setOffline(r.error().kind == network::ApiError::Kind::Transport);
            Q_EMIT toast(tr("Couldn't load the posts: %1").arg(r.error().toString()));
            return;
        }
        setOffline(false);
        const auto fill = repo_->fillGap(accountId_, key, gapId, r->items,
                                         r->next.has_value() || r->items.size() >= kPage);
        shownLimit_ += fill.inserted;
        loadFromCache(QSet<QString>(fill.touchedIds.cbegin(), fill.touchedIds.cend()));
    });
}

// ---- Markers. G15. ---------------------------------------------------------

void SessionController::loadMarkers()
{
    if (!signedIn()) {
        return;
    }
    // This computer's copy first, so the caught-up line can be drawn before
    // the server answers; then the server's, the newer of the two winning
    // (another device may have read further).
    if (repo_) {
        adoptHomeMarker(repo_->marker(accountId_, QStringLiteral("home")));
        notificationsMarker_ = repo_->marker(accountId_, QStringLiteral("notifications"));
        notifications_->setReadMarker(notificationsMarker_);
    }
    const QString accountId = account_.id;
    client_->send(Endpoint::misc::markers({QStringLiteral("home"),
                                           QStringLiteral("notifications")}))
        .then(this, [this, accountId](const network::Result<network::Response>& r) {
            if (account_.id != accountId) {
                return;
            }
            markersLoaded_ = true;
            // What was new when Activities opened, now that it is known.
            const auto settle = [this] {
                Q_EMIT notificationsMarkerLoaded();
                if (notificationsVisible_) {
                    notifications_->setReadMarker(notificationsMarker_);
                    advanceNotificationsMarker();
                }
            };
            if (!r) {
                // A server without markers (a 404) keeps them on this
                // computer only, and is not asked to store them.
                if (r.error().httpStatus == 404 || r.error().httpStatus == 405
                    || r.error().httpStatus == 501) {
                    markersAvailable_ = false;
                }
                settle();
                return;
            }
            const QJsonObject o = r->object();
            adoptHomeMarker(models::readId(
                o.value(u"home").toObject().value(u"last_read_id")));
            const QString notes = models::readId(
                o.value(u"notifications").toObject().value(u"last_read_id"));
            if (models::isNewerId(notes, notificationsMarker_)) {
                notificationsMarker_ = notes;
                if (repo_) {
                    repo_->setMarker(accountId_, QStringLiteral("notifications"), notes);
                }
                notifications_->setReadMarker(notes);
                refreshUnreadCount();
            }
            settle();
        });
}

void SessionController::adoptHomeMarker(const QString& id)
{
    if (id.isEmpty() || !models::isNewerId(id, homeMarker_)) {
        return;
    }
    homeMarker_ = id;
    if (repo_) {
        repo_->setMarker(accountId_, QStringLiteral("home"), id);
    }
    // The line stays where the visit began, until the reader moves on.
    if (!caughtUpSettled_) {
        caughtUpId_ = id;
        if (source_ == QLatin1String("home")) {
            model_->setCaughtUpId(id);
        }
    }
}

void SessionController::markReadUpTo(const QString& entryId)
{
    if (!signedIn() || source_ != QLatin1String("home") || entryId.isEmpty()
        || entryId.startsWith(QLatin1String("gap:"))) {
        return;
    }
    if (!models::isNewerId(entryId, homeMarker_)
        || !models::isNewerId(entryId, pendingHomeMarker_)) {
        return;   // forward only
    }
    pendingHomeMarker_ = entryId;
    // A few seconds after scrolling settles, and not more often than every
    // ten seconds (Apple's rule).
    const qint64 since = lastMarkerSent_.isValid()
                             ? lastMarkerSent_.secsTo(QDateTime::currentDateTimeUtc())
                             : 1000;
    markerTimer_.start(static_cast<int>(std::max<qint64>(3, 10 - since)) * 1000);
}

void SessionController::flushMarkers()
{
    if (markerTimer_.isActive()) {
        markerTimer_.stop();
        sendHomeMarker();
    }
}

void SessionController::sendHomeMarker()
{
    if (pendingHomeMarker_.isEmpty()) {
        return;
    }
    const QString id = pendingHomeMarker_;
    pendingHomeMarker_.clear();
    homeMarker_ = id;
    // From here the reader has moved the marker; the caught-up line stays
    // where this visit began.
    caughtUpSettled_ = true;
    lastMarkerSent_ = QDateTime::currentDateTimeUtc();
    if (repo_) {
        repo_->setMarker(accountId_, QStringLiteral("home"), id);
    }
    if (!markersAvailable_ || !signedIn()) {
        return;
    }
    client_->send(Endpoint::misc::setMarkers(id, {}))
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
            if (!r && r.error().httpStatus == 404) {
                markersAvailable_ = false;
            }
        }));
}

void SessionController::openThread(const QString& statusId)
{
    if (thread_ == nullptr || statusId.isEmpty()) {
        return;
    }
    if (selected_ && selected_->id != statusId) {
        selectPost({});   // the menu is for the post that opened now
    }
    openThreadId_ = statusId;
    pages_.forYou()->opened(statusId);
    loadThread(statusId, false);
}

void SessionController::retryThread()
{
    if (!openThreadId_.isEmpty()) {
        loadThread(openThreadId_, false);
    }
}

void SessionController::selectPost(const QString& statusId)
{
    selected_ = findStatus(statusId);
    Q_EMIT actionsChanged();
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

    client_->send(network::Endpoint::statuses::context(statusId, isNextcloud()))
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
                            .then(this, forThisAccount([this, id](const network::Result<network::Response>& c) {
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
                            }));
                    }
                });
        });
}

void SessionController::amendPost(const QString& statusId, const QJsonObject& social)
{
    const auto amend = [&social](models::Status& s) {
        for (auto it = social.begin(); it != social.end(); ++it) {
            if (it.value().isNull() || (it.value().isArray() && it.value().toArray().isEmpty())) {
                s.social.remove(it.key());
            } else {
                s.social.insert(it.key(), it.value());
            }
        }
    };
    for (TimelineModel* m : timelineModels()) {
        m->modifyStatus(statusId, amend);
    }
    if (repo_) {
        if (auto cached = repo_->status(accountId_, statusId)) {
            amend(*cached);
            repo_->updateStatus(accountId_, *cached);
        }
    }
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

// ---- What the buttons on a desktop notification did. 08 §5. ---------------

void SessionController::adoptStatusOf(const QString& accountId, const models::Status& fresh)
{
    if (!signedIn() || accountId != account_.id) {
        return;
    }
    adoptFreshStatus(fresh);
    if (notifications_ != nullptr) {
        notifications_->modifyStatus(fresh.id, [&fresh](models::Status& s) { s = fresh; });
    }
}

void SessionController::noteReplySent(const QString& accountId, const QString& parentId)
{
    if (!signedIn() || accountId != account_.id) {
        return;
    }
    for (TimelineModel* m : timelineModels()) {
        m->modifyStatus(parentId, [](models::Status& s) { ++s.repliesCount; });
    }
    if (openThreadId() == parentId) {
        loadThread(parentId, true);
    }
}

bool SessionController::readNotificationsUpTo(const QString& accountId, const QString& id) const
{
    if (signedIn() && accountId == account_.id) {
        return !models::isNewerId(id, notificationsMarker_);
    }
    return repo_ && !models::isNewerId(id, repo_->marker(accountId, QStringLiteral("notifications")));
}

void SessionController::noteNotificationsRead(const QString& accountId, const QString& newestId)
{
    if (repo_ && !readNotificationsUpTo(accountId, newestId)) {
        repo_->setMarker(accountId, QStringLiteral("notifications"), newestId);
    }
    if (!signedIn() || accountId != account_.id
        || !models::isNewerId(newestId, notificationsMarker_)) {
        return;
    }
    notificationsMarker_ = newestId;
    if (notifications_ != nullptr) {
        notifications_->setReadMarker(newestId);
    }
    refreshUnreadCount();
}

// ---- The thread's reply field. G30. ----------------------------------------

QStringList SessionController::replyHandles(const models::Status& status,
                                            const QString& words) const
{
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
    addressee(status.account.id, status.account.acct);
    for (const models::Mention& m : status.mentions) {
        addressee(m.id, m.acct);
    }
    return handles;
}

QString SessionController::quickReplyText(const QString& statusId, const QString& typed)
{
    const QString words = typed.trimmed();
    const auto status = findStatus(statusId);
    const QStringList handles = status ? replyHandles(*status, words) : QStringList();
    return handles.isEmpty() ? words : handles.join(u' ') + u' ' + words;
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
        .then(this, forThisAccount([this, quotedId](const network::Result<models::Status>& r) {
            quotesRequested_.remove(quotedId);
            const std::optional<models::Status> quoted =
                r ? std::optional<models::Status>(r->displayed()) : std::nullopt;
            for (TimelineModel* m : timelineModels()) {
                m->setQuote(quotedId, quoted);
            }
        }));
}

void SessionController::closeThread()
{
    openThreadId_.clear();
    if (thread_ != nullptr) {
        // Closed while it was loading, or after it failed: neither stays
        // behind in the empty pane.
        thread_->clear();
        thread_->setError({});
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
    out.append(search_.trendingStatuses());
    out.append(&catchUp_);
    out.append(pinned_.model());
    // G30 — the open thread is a list like any other.
    if (thread_ != nullptr) {
        out.append(thread_);
    }
    for (const QPointer<ThreadModel>& m : std::as_const(windowThreads_)) {
        if (m != nullptr) {
            out.append(m.data());
        }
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
    // A post known only from Activities: a mention, a reply.
    if (notifications_ != nullptr) {
        if (auto s = notifications_->statusById(statusId)) {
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
        Q_EMIT toast(which == Interaction::Favourite ? tr("Sign in to favorite posts.")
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
            what = on ? tr("Couldn't favorite this post: %1") : tr("Couldn't remove this post from favorites: %1");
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
            if (notifications_ != nullptr) {
                notifications_->modifyStatus(id, [on](models::Status& st) { st.muted = on; });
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
            // 08 §8 rule 3 — out of every list and the cache.
            removeEverywhere(statusId);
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

void SessionController::muteAccountFor(const QString& accountId, int durationSeconds,
                                       bool notifications)
{
    moderateAccount(accountId, false, std::max(0, durationSeconds), notifications);
}

void SessionController::requestBlockAccount(const QString& accountId, const QString& name)
{
    if (signedIn() && !accountId.isEmpty() && accountId != account_.serverAccountId) {
        Q_EMIT moderationConfirmationRequested(QStringLiteral("block"), accountId, name);
    }
}

void SessionController::requestMuteAccount(const QString& accountId, const QString& name)
{
    if (signedIn() && !accountId.isEmpty() && accountId != account_.serverAccountId) {
        Q_EMIT moderationConfirmationRequested(QStringLiteral("mute"), accountId, name);
    }
}

void SessionController::moderateAccount(const QString& accountId, bool block,
                                        int durationSeconds, bool notifications)
{
    if (!signedIn() || accountId.isEmpty() || accountId == account_.serverAccountId) {
        return;
    }
    QString name = profile_.accountId() == accountId ? profile_.displayName() : QString();
    for (const TimelineModel* m : timelineModels()) {
        for (int row = 0; row < m->rowCount() && name.isEmpty(); ++row) {
            if (m->accountIdAt(row) == accountId) {
                name = m->authorNameAt(row);
            }
        }
    }
    const QString session = account_.id;
    // Muting is Apple's and the web app's default: notifications too, for
    // good — unless the mute dialog said otherwise (G60).
    const Endpoint endpoint = block ? Endpoint::accounts::block(accountId, true)
                                    : Endpoint::accounts::mute(accountId, notifications,
                                                               durationSeconds);
    RelationshipStore::forClient(client_)->mutate(accountId, endpoint,
        [block, notifications](models::Relationship& r) {
            if (block) {
                r.blocking = true;
                r.following = false;
                r.followedBy = false;
                r.requested = false;
                r.notifying = false;
            } else {
                r.muting = true;
                r.mutingeNotifications = notifications;
            }
        }, this, [this, session, accountId, block, name](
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

void SessionController::editStatus(const QString& statusId)
{
    if (composer_ != nullptr && signedIn()) {
        composer_->beginEdit(statusId);
    }
}

void SessionController::requestRedraft(const QString& statusId)
{
    if (signedIn() && !statusId.isEmpty()) {
        Q_EMIT redraftConfirmationRequested(statusId);
    }
}

void SessionController::redraftStatus(const QString& statusId)
{
    if (composer_ != nullptr && signedIn()) {
        composer_->redraft(statusId);
    }
}

QVariantList SessionController::continueWatching() const
{
    if (!signedIn()) {
        return {};
    }
    return QSettings().value(QStringLiteral("accounts/%1/continueWatching").arg(accountId_)).toList();
}

double SessionController::watchPosition(const QString& statusId) const
{
    for (const QVariant& v : continueWatching()) {
        const QVariantMap entry = v.toMap();
        if (entry.value(QStringLiteral("statusId")).toString() == statusId) {
            return entry.value(QStringLiteral("position")).toDouble();
        }
    }
    return 0;
}

void SessionController::reportWatched(const QVariantMap& entry)
{
    if (!signedIn()) {
        return;
    }
    const QString id = entry.value(QStringLiteral("statusId")).toString();
    const double position = entry.value(QStringLiteral("position")).toDouble();
    const double duration = entry.value(QStringLiteral("duration")).toDouble();
    QVariantList list = continueWatching();
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (list.at(i).toMap().value(QStringLiteral("statusId")).toString() == id) {
            list.removeAt(i);
            break;
        }
    }
    // Barely started or all but finished is not something to come back to.
    if (duration > 0 && position > 5 && position < duration * 0.95) {
        list.prepend(entry);
    }
    while (list.size() > 20) {
        list.removeLast();
    }
    QSettings().setValue(QStringLiteral("accounts/%1/continueWatching").arg(accountId_), list);
    Q_EMIT watchingChanged();
}

void SessionController::forgetWatched(const QString& statusId)
{
    QVariantMap gone{{QStringLiteral("statusId"), statusId}};
    reportWatched(gone);
}

void SessionController::toggleReaction(const QString& statusId, const QString& name)
{
    if (!reactionsAvailable() || statusId.isEmpty() || name.isEmpty()) {
        return;
    }
    bool mine = false;
    if (const auto status = findStatus(statusId)) {
        for (const models::Reaction& r : status->displayed().reactions) {
            mine = mine || (r.name == name && r.me);
        }
    }
    // At once on screen; the server's answer is the post as it now is.
    const auto change = [name, mine](QList<models::Reaction>& reactions) {
        for (qsizetype i = 0; i < reactions.size(); ++i) {
            if (reactions[i].name == name) {
                reactions[i].count += mine ? -1 : 1;
                reactions[i].me = !mine;
                if (reactions[i].count <= 0) {
                    reactions.removeAt(i);
                }
                return;
            }
        }
        if (!mine) {
            models::Reaction r;
            r.name = name;
            r.count = 1;
            r.me = true;
            reactions.append(r);
        }
    };
    const auto withReactions = [](auto edit) {
        return [edit](models::Status& s) {
            if (s.reblog) {
                // A boost holds the post it boosts read-only; it gets a new copy.
                models::Status boosted = *s.reblog;
                edit(boosted.reactions);
                s.reblog = std::make_shared<const models::Status>(std::move(boosted));
            } else {
                edit(s.reactions);
            }
        };
    };
    std::optional<QList<models::Reaction>> before;
    if (const auto status = findStatus(statusId)) {
        before = status->displayed().reactions;
    }
    for (TimelineModel* m : timelineModels()) {
        m->modifyStatus(statusId, withReactions(change));
    }
    const auto endpoint = mine ? network::Endpoint::reactions::unreact(statusId, name)
                               : network::Endpoint::reactions::react(statusId, name);
    client_->send(endpoint).then(this, forThisAccount([this, statusId, before, withReactions](
                                     const network::Result<network::Response>& r) {
        if (!r) {
            // The server's word stands: the reaction it still has, or never
            // got, shows as it was.
            if (before) {
                for (TimelineModel* m : timelineModels()) {
                    m->modifyStatus(statusId, withReactions(
                        [before](QList<models::Reaction>& now) { now = *before; }));
                }
            }
            Q_EMIT toast(tr("Couldn't change the reaction"));
            return;
        }
        if (const auto fresh = models::Status::fromJson(r->object())) {
            adoptFreshStatus(*fresh);
        }
    }));
}

void SessionController::quoteStatus(const QString& statusId)
{
    if (composer_ == nullptr || !signedIn()) {
        return;
    }
    if (const auto status = findStatus(statusId)) {
        const models::Status& shown = status->displayed();
        composer_->quote(shown.id, shown.account.bestName(),
                         shown.hasContentWarning()
                             ? tr("Content warning: %1").arg(shown.spoilerText)
                             : html::Parser::plainText(shown.content),
                         shown.url ? shown.url->toString() : shown.uri);
    }
}

void SessionController::openQuotes(const QString& statusId)
{
    saved_.show(network::Endpoint::quotes::of(statusId), tr("Quotes of this post"));
}

void SessionController::requestDetachQuote(const QString& ownStatusId, const QString& quotingId)
{
    if (signedIn() && !ownStatusId.isEmpty() && !quotingId.isEmpty()) {
        Q_EMIT detachConfirmationRequested(ownStatusId, quotingId);
    }
}

void SessionController::detachQuote(const QString& ownStatusId, const QString& quotingId)
{
    if (!signedIn()) {
        return;
    }
    client_->send(network::Endpoint::quotes::revoke(ownStatusId, quotingId))
        .then(this, forThisAccount([this, quotingId](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT toast(tr("Couldn't remove your post from the quote"));
                return;
            }
            // The quote shows the notice now instead of the post.
            for (TimelineModel* m : timelineModels()) {
                m->modifyStatus(quotingId, [](models::Status& s) {
                    s.quoteState = QStringLiteral("revoked");
                    s.quote.reset();
                });
            }
            Q_EMIT toast(tr("Your post was removed from the quote"));
        }));
}

void SessionController::refreshRole()
{
    rolePermissions_ = 0;
    if (!signedIn()) {
        return;
    }
    const QString accountId = account_.id;
    client_->account(network::Endpoint::accounts::verifyCredentials())
        .then(this, [this, accountId](const network::Result<models::Account>& r) {
            if (r && account_.id == accountId) {
                rolePermissions_ = r->rolePermissions;
                gettingStarted_.consider(*r);
                Q_EMIT stateChanged();
            }
        });
}

void SessionController::actAs(const QString& localAccountId, const QString& statusId, const QString& action)
{
    if (!accounts_ || localAccountId == account_.id) {
        return;
    }
    const auto stored = accounts_->byId(localAccountId);
    const auto status = findStatus(statusId);
    if (!stored || !status) {
        return;
    }
    const models::Status& shown = status->displayed();
    const QString address = shown.url ? shown.url->toString() : shown.uri;
    const auto token = platform::CredentialStore::instance().retrieve(
        QString::fromLatin1(platform::CredentialStore::kTokenService), stored->id);
    if (address.isEmpty() || !token || token->isEmpty() || stored->needsReauthentication) {
        Q_EMIT toast(tr("Sign in again as @%1 first.").arg(stored->handle));
        return;
    }
    // A client of its own, signed in as the other account, for these two
    // requests only.
    auto* other = new network::ApiClient(this);
    other->setApiBase(stored->apiBase);
    other->setAccessToken(*token);
    const QString handle = stored->handle;
    const auto fail = [this, other, handle](const QString& why) {
        Q_EMIT toast(tr("Couldn't do that as @%1: %2").arg(handle, why));
        other->deleteLater();
    };
    other->send(network::Endpoint::misc::search(address, QStringLiteral("statuses"), true, 1))
        .then(this, [this, other, action, handle, fail](const network::Result<network::Response>& r) {
            const QString id = r ? r->object().value(u"statuses").toArray().first().toObject()
                                       .value(u"id").toString()
                                 : QString();
            if (id.isEmpty()) {
                fail(r ? tr("their server can't find the post") : r.error().toString());
                return;
            }
            const network::Endpoint e = action == QLatin1String("reblog")   ? network::Endpoint::statuses::reblog(id, true)
                                      : action == QLatin1String("bookmark") ? network::Endpoint::statuses::bookmark(id, true)
                                                                            : network::Endpoint::statuses::favourite(id, true);
            other->send(e).then(this, [this, other, action, handle, fail](const network::Result<network::Response>& done) {
                if (!done) {
                    fail(done.error().toString());
                    return;
                }
                Q_EMIT toast(action == QLatin1String("reblog")     ? tr("Boosted as @%1").arg(handle)
                             : action == QLatin1String("bookmark") ? tr("Bookmarked as @%1").arg(handle)
                                                                   : tr("Favorited as @%1").arg(handle));
                other->deleteLater();
            });
        });
}

void SessionController::allowModeration()
{
    if (!signedIn() || !accounts_) {
        return;
    }
    const auto stored = accounts_->byId(account_.id);
    if (!stored) {
        return;
    }
    signInFlow_->beginAt(QStringLiteral("again"), u'@' + stored->handle, stored->apiBase);
    signInFlow_->askForModeration(true);
    Q_EMIT signInRequested();
}

QString SessionController::countsPendingKey() const
{
    return QStringLiteral("accounts/%1/countsPending").arg(accountId_);
}

void SessionController::pullCountsPreference()
{
    if (!signedIn() || !capabilities_.isNextcloudSocial()) return;
    auto* call = new ApiCall(client_, QStringLiteral("GET"), QStringLiteral("/api/v1/social/counts"), {}, this);
    connect(call, &ApiCall::finished, this, [this, call, visit = accountVisit_, edit = countsEdit_](
                                                bool ok, const QVariant& data, const QString&) {
        if (visit != accountVisit_ || edit != countsEdit_ || !signedIn()) return;
        const QVariant hide = data.toMap().value(QStringLiteral("hide"));
        countsPreferenceReady_ = true;
        if (ok && hide.metaType().id() == QMetaType::Bool) {
            countsConfirmed_ = !hide.toBool();
            resetStatusCounts(countsConfirmed_);
            settings_->adoptShowCounts(countsConfirmed_);
        } else {
            // Legacy servers without the preference endpoint keep the
            // local display choice. A transport failure is not proof that
            // a previously supported route disappeared.
            countsLocalOnly_ = call->status() == 404 || call->status() == 405;
            resetStatusCounts(false);
        }
    });
}

void SessionController::editCountsPreference(bool show)
{
    if (!capabilities_.isNextcloudSocial()) return;
    if (!signedIn()) {
        settings_->adoptShowCounts(show);
        return;
    }
    ++countsEdit_;
    if (countsLocalOnly_) {
        countsConfirmed_ = show;
        settings_->adoptShowCounts(show);
        resetStatusCounts(false);
        return;
    }
    countsDesired_ = show;
    QSettings().setValue(countsPendingKey(), show);
    // Never paint a hidden response as a real zero or start a count request
    // before the server has applied the new preference.
    countsPreferenceReady_ = false;
    resetStatusCounts(false);
    writeCountsPreference();
}

void SessionController::writeCountsPreference()
{
    if (countsWriting_ || !countsDesired_ || !signedIn()) return;
    countsWriting_ = true;
    const bool show = *countsDesired_;
    const quint64 edit = countsEdit_;
    auto* call = new ApiCall(client_, QStringLiteral("PATCH"), QStringLiteral("/api/v1/social/counts"),
                             QVariantMap{{QStringLiteral("hide"), !show}}, this);
    connect(call, &ApiCall::finished, this, [this, call, visit = accountVisit_, edit, show](
                                               bool ok, const QVariant& data, const QString& error) {
        if (visit != accountVisit_ || !signedIn()) return;
        countsWriting_ = false;
        const QVariant hide = data.toMap().value(QStringLiteral("hide"));
        const bool valid = ok && hide.metaType().id() == QMetaType::Bool;
        const bool legacy = call->status() == 404 || call->status() == 405;
        if (valid) countsConfirmed_ = !hide.toBool();
        if (legacy) {
            countsLocalOnly_ = true;
            countsConfirmed_ = countsDesired_.value_or(show);
        }
        // Serialize changes to the same server. If another edit is waiting,
        // only its last value is written, never an older value after it.
        if (!legacy && edit != countsEdit_ && (!valid || countsDesired_ != countsConfirmed_)) {
            writeCountsPreference();
            return;
        }
        countsDesired_.reset();
        QSettings().remove(countsPendingKey());
        countsPreferenceReady_ = true;
        resetStatusCounts(countsConfirmed_ && !legacy && valid);
        settings_->adoptShowCounts(countsConfirmed_);
        if (!valid && !legacy) {
            Q_EMIT toast(error.isEmpty() ? tr("Couldn't save whether the numbers are shown.") : error);
            // Resolve an ambiguous failed write against the server's actual
            // preference, without overwriting a subsequent edit.
            pullCountsPreference();
        }
    });
}

void SessionController::resetStatusCounts(bool recover)
{
    ++countsRecoveryGeneration_;
    countsRecovery_ = recover;
    countsReadyIds_.clear();
    countsRequestedIds_.clear();
    countsQueue_.clear();
    countsRequests_ = 0;
    Q_EMIT statusCountsReset();
}

bool SessionController::statusCountsReady(const QString& statusId) const
{
    if (!signedIn() || !capabilities_.isNextcloudSocial() || countsLocalOnly_) return true;
    return countsPreferenceReady_ && countsConfirmed_
           && (!countsRecovery_ || countsReadyIds_.contains(statusId));
}

void SessionController::requestStatusCounts(const QString& statusId)
{
    if (statusId.isEmpty() || !signedIn() || !countsPreferenceReady_ || !countsConfirmed_
        || !countsRecovery_ || !settings_->showCounts() || countsRequestedIds_.contains(statusId)) return;
    countsRequestedIds_.insert(statusId);
    countsQueue_.append(statusId);
    pumpStatusCounts();
}

void SessionController::pumpStatusCounts()
{
    // Deduplicate every pane and keep at most four requests in flight. A
    // long cached feed is not fetched all over again just because numbers
    // were enabled; existing and subsequently recycled rows ask on demand.
    constexpr int kCountsConcurrency = 4;
    while (countsRequests_ < kCountsConcurrency && !countsQueue_.isEmpty()) {
        if (!signedIn() || !countsPreferenceReady_ || !countsConfirmed_ || !countsRecovery_) return;
        const QString id = countsQueue_.takeFirst();
        ++countsRequests_;
        const quint64 generation = countsRecoveryGeneration_;
        const int visit = accountVisit_;
        client_->status(Endpoint::statuses::fetch(id)).then(this,
            [this, generation, visit, id](const network::Result<models::Status>& result) {
                if (visit != accountVisit_ || generation != countsRecoveryGeneration_ || !signedIn()) return;
                --countsRequests_;
                if (result && result->displayed().id == id) {
                    const auto& fresh = result->displayed();
                    const auto apply = [&fresh](models::Status& status) {
                        // Preserve interaction flags, text, translations,
                        // quotes, and any local changes; only recover numbers.
                        status.repliesCount = fresh.repliesCount;
                        // If an optimistic interaction happened while this
                        // read was travelling, preserve its one-count delta.
                        status.reblogsCount = std::max(0, fresh.reblogsCount
                            + static_cast<int>(status.reblogged) - static_cast<int>(fresh.reblogged));
                        status.favouritesCount = std::max(0, fresh.favouritesCount
                            + static_cast<int>(status.favourited) - static_cast<int>(fresh.favourited));
                    };
                    auto models = timelineModels();
                    if (!models.contains(search_.trendingStatuses())) models.append(search_.trendingStatuses());
                    for (auto* model : models) model->modifyStatus(id, apply);
                    if (repo_) {
                        if (auto cached = repo_->status(accountId_, id)) {
                            apply(*cached);
                            repo_->updateStatus(accountId_, *cached);
                        }
                    }
                    countsReadyIds_.insert(id);
                    Q_EMIT statusCountsRefreshed(id);
                } else {
                    countsRequestedIds_.remove(id); // retry when the row returns
                }
                pumpStatusCounts();
            });
    }
}

QObject* SessionController::nextcloudApi(const QString& method, const QString& path, const QVariant& body)
{
    auto* call = new ApiCall(signedIn() ? client_ : nullptr, method, path, body, this,
                             network::Endpoint::Auth::NextcloudLogin);
    QQmlEngine::setObjectOwnership(call, QQmlEngine::CppOwnership);
    return call;
}

void SessionController::passNextcloudLogin()
{
    // Only where the connected Nextcloud is the one this account lives on:
    // another server gets neither its name nor its password.
    const bool same = nextcloud_->connected()
                   && network::isSameOrigin(nextcloud_->serverUrl(), apiBase_);
    client_->setNextcloudLogin(same ? nextcloud_->user() : QString(),
                               same ? nextcloud_->appPassword() : QString());
    posting_->setNextcloudLogin(account_.id, same ? nextcloud_->user() : QString(),
                                same ? nextcloud_->appPassword() : QString());
    Q_EMIT nextcloudLoginChanged();
}

void SessionController::passPostingAccount()
{
    PostingAccount me;
    if (hasAccount()) {
        me = posting_->adopt(account_, token_);
        me.capabilities = capabilities_;
        // Settings knows the server's own choices as well.
        me.visibility = settings_->defaultVisibility();
        me.language = settings_->defaultLanguage();
        me.sensitive = settings_->defaultSensitive();
    }
    postingClient_ = me.client;
    postingUploader_ = me.uploader;
    chat_.setUploader(postingUploader_, me.capabilities.limits.maxMediaAttachments);
    if (composer_ != nullptr) {
        composer_->setAccount(me);
    }
}

QObject* SessionController::api(const QString& method, const QString& path, const QVariant& body)
{
    auto* call = new ApiCall(signedIn() ? client_ : nullptr, method, path, body, this);
    QQmlEngine::setObjectOwnership(call, QQmlEngine::CppOwnership);
    return call;
}

void SessionController::openFeed(const QString& path, const QString& title)
{
    network::Endpoint e;
    QString route = path.startsWith(u'/') ? path.mid(1) : path;
    if (const qsizetype q = route.indexOf(u'?'); q >= 0) {
        e.query = QUrlQuery(route.mid(q + 1));
        route = route.left(q);
    }
    e.path = route;
    saved_.show(e, title);
}

bool SessionController::saveTextFile(const QUrl& file, const QString& text)
{
    QFile out(file.toLocalFile());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Q_EMIT toast(tr("Couldn't write the file"));
        return false;
    }
    out.write(text.toUtf8());
    Q_EMIT toast(tr("Saved"));
    return true;
}

QVariantMap SessionController::storageUsage() const
{
    qint64 posts = 0;
    if (db_ != nullptr && db_->filePath() != QLatin1String(":memory:")) {
        for (const QString& suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            posts += QFileInfo(db_->filePath() + suffix).size();
        }
    }
    return {{QStringLiteral("posts"), posts}, {QStringLiteral("images"), ImageCacheFactory::size()}};
}

void SessionController::composeWith(const QString& text, const QList<QUrl>& files)
{
    if (composer_ == nullptr || !signedIn()) {
        return;
    }
    // Never into a published post, nor into another account's words.
    if ((composer_->mode() == QLatin1String("edit") || !composer_->authorIsShown())
        && !composer_->setAside()) {
        return;
    }
    if (!text.isEmpty()) {
        composer_->setBody(composer_->body().isEmpty() ? text : composer_->body() + u'\n' + text);
    }
    for (const QUrl& file : files) {
        if (file.isLocalFile()) {
            composer_->attachments()->attach(file);
        }
    }
    Q_EMIT composeRequested();
}

QObject* SessionController::newThreadModel()
{
    auto* model = new ThreadModel(this);
    QQmlEngine::setObjectOwnership(model, QQmlEngine::CppOwnership);
    windowThreads_.append(model);
    return model;
}

void SessionController::releaseThreadModel(QObject* model)
{
    auto* thread = qobject_cast<ThreadModel*>(model);
    windowThreads_.removeAll(thread);
    if (thread != nullptr) {
        thread->deleteLater();
    }
}

void SessionController::loadThreadInto(QObject* model, const QString& statusId)
{
    QPointer<ThreadModel> thread = qobject_cast<ThreadModel*>(model);
    if (thread == nullptr || statusId.isEmpty()) {
        return;
    }
    const auto known = findStatus(statusId);
    if (known) {
        thread->setThread(*known, {}, {});
    }
    thread->setLoading(true);
    client_->send(network::Endpoint::statuses::context(statusId, isNextcloud()))
        .then(this, forThisAccount([this, thread, statusId](const network::Result<network::Response>& r) {
            if (thread == nullptr) {
                return;   // the window closed
            }
            if (!r) {
                thread->setError(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                   : r.error().serverMessage);
                return;
            }
            const QJsonObject o = r->object();
            const auto ancestors = models::lossyArray<models::Status>(o.value(u"ancestors").toArray());
            const auto descendants = models::lossyArray<models::Status>(o.value(u"descendants").toArray());
            client_->status(network::Endpoint::statuses::fetch(statusId))
                .then(this, forThisAccount([thread, ancestors, descendants](const network::Result<models::Status>& s) {
                    if (thread == nullptr) {
                        return;
                    }
                    if (!s) {
                        thread->setError(s.error().toString());
                        return;
                    }
                    thread->setThread(*s, ancestors, descendants);
                    thread->setLoading(false);
                }));
        }));
}

QVariantMap SessionController::statusCard(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return {};
    }
    const models::Status& s = status->reblog ? *status->reblog : *status;
    const html::RichText rich = html::Parser::parseStatus(s);
    const QString host = s.url ? s.url->host() : account_.instanceHost;
    return {{QStringLiteral("author"), s.account.bestName()},
            {QStringLiteral("handle"), u'@' + s.account.acct},
            {QStringLiteral("avatar"), s.account.avatar ? s.account.avatar->toString() : QString()},
            {QStringLiteral("styled"), rich.styled},
            {QStringLiteral("plain"), rich.plain},
            {QStringLiteral("warning"), s.spoilerText},
            {QStringLiteral("date"), s.createdAt
                                         ? QLocale().toString(s.createdAt->toLocalTime().date(), QLocale::LongFormat)
                                               + QStringLiteral(", ")
                                               + QLocale().toString(s.createdAt->toLocalTime().time(), QLocale::ShortFormat)
                                         : QString()},
            {QStringLiteral("server"), host}};
}

QVariantMap SessionController::threadArticle()
{
    if (thread_ == nullptr || thread_->rowCount() == 0) {
        return {};
    }
    QString authorId;
    QString author;
    QString handle;
    QVariantList paragraphs;
    int words = 0;
    for (int row = 0; row < thread_->rowCount(); ++row) {
        const auto status = findStatus(thread_->statusIdAt(row));
        if (!status) {
            continue;
        }
        if (authorId.isEmpty()) {
            authorId = status->account.id;
            author = status->account.bestName();
            handle = u'@' + status->account.acct;
        }
        // The author's own posts make the article; replies from others are
        // the conversation around it, not part of it.
        if (status->account.id != authorId) {
            continue;
        }
        const html::RichText rich = html::Parser::parseStatus(*status);
        paragraphs.append(rich.styledWithAddresses());
        words += static_cast<int>(rich.plain.split(QRegularExpression(QStringLiteral("\\s+")),
                                                   Qt::SkipEmptyParts).size());
    }
    return {{QStringLiteral("author"), author},
            {QStringLiteral("handle"), handle},
            {QStringLiteral("count"), paragraphs.size()},
            {QStringLiteral("words"), words},
            {QStringLiteral("minutes"), std::max(1, (words + 229) / 230)},
            {QStringLiteral("paragraphs"), paragraphs}};
}

QString SessionController::threadPlainText()
{
    QStringList lines;
    if (thread_ == nullptr) {
        return {};
    }
    for (int row = 0; row < thread_->rowCount(); ++row) {
        const auto status = findStatus(thread_->statusIdAt(row));
        if (status) {
            lines << status->account.bestName() + QStringLiteral(": ")
                         + html::Parser::parseStatus(*status).plain.simplified();
        }
    }
    return lines.join(u'\n');
}

void SessionController::showPinned(const QVariantMap& feed)
{
    const QString kind = feed.value(QStringLiteral("kind")).toString();
    const QString title = feed.value(QStringLiteral("title")).toString();
    if (kind == QLatin1String("list")) {
        pinned_.showList(feed.value(QStringLiteral("id")).toString(), title);
    } else if (kind == QLatin1String("bookmarks")) {
        pinned_.showBookmarks();
    } else if (kind == QLatin1String("favourites")) {
        pinned_.showFavourites();
    } else if (kind == QLatin1String("tag")) {
        // GET /api/v1/timelines/tag/:tag?any[]=…&all[]=…&none[]=…&local=
        QString tag = feed.value(QStringLiteral("id")).toString();
        while (tag.startsWith(u'#')) {
            tag.remove(0, 1);
        }
        if (tag.isEmpty()) {
            return;
        }
        network::Endpoint e = network::Endpoint::timelines::tag(tag);
        for (const char* key : {"any", "all", "none"}) {
            for (const QVariant& t : feed.value(QString::fromLatin1(key)).toList()) {
                const QString name = t.toString().remove(u'#').trimmed();
                if (!name.isEmpty()) {
                    e.query.addQueryItem(QString::fromLatin1(key) + QStringLiteral("[]"), name);
                }
            }
        }
        if (feed.value(QStringLiteral("local")).toBool()) {
            e.query.addQueryItem(QStringLiteral("local"), QStringLiteral("true"));
        }
        pinned_.show(e, title.isEmpty() ? u'#' + tag : title);
    }
}

QVariantMap SessionController::catchUp(const QString& sort, const QString& person, const QString& kind)
{
    // My Feed as held, newer than the caught-up line (all of it the first
    // time, when there is no line yet), boosts counted as their boosters'.
    QList<models::Status> fresh;
    if (source_ == QLatin1String("home")) {
        for (const models::Status& s : model_->statuses()) {
            if (caughtUpId_.isEmpty() || models::isNewerId(s.id, caughtUpId_)) {
                fresh.append(s);
            }
        }
    }
    const auto kindOf = [](const models::Status& s) {
        const models::Status& d = s.displayed();
        for (const models::MediaAttachment& a : d.attachments) {
            if (a.kind == models::AttachmentKind::Video || a.kind == models::AttachmentKind::Gifv) {
                return QStringLiteral("video");
            }
        }
        if (!d.attachments.isEmpty()) {
            return QStringLiteral("photo");
        }
        if (d.card) {
            return QStringLiteral("link");
        }
        return QStringLiteral("text");
    };
    QHash<QString, int> counts;
    QHash<QString, QString> names;
    for (const models::Status& s : std::as_const(fresh)) {
        ++counts[s.account.id];
        names.insert(s.account.id, s.account.bestName());
    }
    QList<models::Status> shown;
    for (const models::Status& s : std::as_const(fresh)) {
        if ((person.isEmpty() || s.account.id == person) && (kind.isEmpty() || kindOf(s) == kind)) {
            shown.append(s);
        }
    }
    if (sort == QLatin1String("replies") || sort == QLatin1String("boosts")) {
        const bool replies = sort == QLatin1String("replies");
        std::stable_sort(shown.begin(), shown.end(), [replies](const models::Status& a, const models::Status& b) {
            const models::Status& x = a.displayed();
            const models::Status& y = b.displayed();
            return replies ? x.repliesCount > y.repliesCount : x.reblogsCount > y.reblogsCount;
        });
    }
    catchUp_.setStatuses(shown);
    QList<QString> ids = counts.keys();
    std::sort(ids.begin(), ids.end(), [&counts, &names](const QString& a, const QString& b) {
        return counts.value(a) != counts.value(b) ? counts.value(a) > counts.value(b) : names.value(a) < names.value(b);
    });
    QVariantList people;
    for (const QString& id : std::as_const(ids)) {
        people.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), names.value(id)},
                                  {QStringLiteral("count"), counts.value(id)}});
    }
    return {{QStringLiteral("total"), fresh.size()}, {QStringLiteral("shown"), shown.size()},
            {QStringLiteral("people"), people}, {QStringLiteral("onHome"), source_ == QLatin1String("home")}};
}

int SessionController::translateThread()
{
    if (thread_ == nullptr || !translationAvailable()) {
        return 0;
    }
    int asked = 0;
    for (int row = 0; row < thread_->rowCount(); ++row) {
        const QString id = thread_->statusIdAt(row);
        const auto status = findStatus(id);
        if (!status || status->language.isEmpty()) {
            continue;
        }
        const QString target = intelligence::TranslationService::targetLanguageFor(
            status->language, intelligence::TranslationService::systemPreferredLanguages(),
            capabilities_);
        if (!target.isEmpty()) {
            translation_->translate(id, status->language, target);
            ++asked;
        }
    }
    return asked;
}

void SessionController::showThreadOriginals()
{
    if (thread_ == nullptr) {
        return;
    }
    for (int row = 0; row < thread_->rowCount(); ++row) {
        undoTranslation(thread_->statusIdAt(row));
    }
}

void SessionController::copyImage(const QVariant& image)
{
    const QImage picture = image.value<QImage>();
    if (picture.isNull()) {
        return;
    }
    QGuiApplication::clipboard()->setImage(picture);
    Q_EMIT toast(tr("Copied"));
}

QUrl SessionController::eventCalendarFile(const QString& statusId)
{
    const auto status = findStatus(statusId);
    if (!status) {
        return {};
    }
    const models::Status& s = status->displayed();
    const QString calendar = eventCalendar(s);
    if (calendar.isEmpty()) {
        return {};
    }
    // In a folder of its own that goes when the app quits: the calendar has
    // read the file long before.
    if (eventFiles_ == nullptr) {
        eventFiles_ = std::make_unique<QTemporaryDir>();
    }
    const QString path = eventFiles_->filePath(QStringLiteral("aloha-event-%1.ics")
                                                   .arg(QString(s.id).remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")))));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return {};
    }
    file.write(calendar.toUtf8());
    return QUrl::fromLocalFile(path);
}

void SessionController::clearCache()
{
    if (db_ != nullptr) {
        db_->clearCachedContent();
        timelineExhausted_ = false;
        homeContinuous_ = false;
        QSqlDatabase conn = db_->connection();
        QSqlQuery(conn).exec(QStringLiteral("VACUUM"));
    }
    ImageCacheFactory::clear();
    Q_EMIT toast(tr("Cache cleared"));
    if (signedIn()) {
        refresh();
    }
}

void SessionController::handleLaunch(const QStringList& arguments)
{
    Q_EMIT raiseRequested();
    for (const LaunchAction& a : resolveLaunch(arguments)) {
        switch (a.kind) {
        case LaunchAction::Kind::Compose:
            if (composer_ != nullptr && signedIn()
                && ((a.text.isEmpty() && a.files.isEmpty()) || composer_->setAside())) {
                if (!a.text.isEmpty()) {
                    composer_->setBody(a.text);
                }
                for (const QString& file : a.files) {
                    composer_->attachments()->attach(QUrl(file));
                }
                Q_EMIT composeRequested();
            }
            break;
        case LaunchAction::Kind::Open:
            activateLink(a.text, QStringLiteral("url"));
            break;
        case LaunchAction::Kind::Tag:
            openHashtag(a.text);
            break;
        case LaunchAction::Kind::Mode:
            Q_EMIT modeRequested(a.mode);
            break;
        case LaunchAction::Kind::Settings:
            Q_EMIT settingsRequested();
            break;
        case LaunchAction::Kind::Show:
            break;
        }
    }
}

void SessionController::copyLink(const QString& statusId)
{
    if (const auto status = findStatus(statusId); status && status->url) {
        QGuiApplication::clipboard()->setText(status->url->toString());
        Q_EMIT toast(tr("Link copied"));
    }
}

bool SessionController::performAction(const QString& actionId)
{
    if (actionId.startsWith(QLatin1String("post."))) {
        const QString focused = selected_              ? selected_->id
                                : thread_ != nullptr ? thread_->focusedStatusId()
                                                       : QString();
        if (!actionEnabled(actionId)) {
            return true;   // ours, but there is nothing to act on
        }
        if (actionId == QLatin1String("post.open")) {
            openThread(focused);
        } else if (actionId == QLatin1String("post.reply")) {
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
        } else if (actionId == QLatin1String("post.edit")) {
            editStatus(focused);
        } else if (actionId == QLatin1String("post.redraft")) {
            requestRedraft(focused);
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
    if (actionId == QLatin1String("account.add")) {
        addAccount();
        return true;
    }
    return false;
}

bool SessionController::actionEnabled(const QString& actionId) const
{
    if (actionId.startsWith(QLatin1String("post."))) {
        const auto status = selected_              ? selected_
                            : thread_ != nullptr ? thread_->focusedStatus()
                                                   : std::nullopt;
        if (!status) {
            return false;
        }
        if (actionId == QLatin1String("post.open")) {
            return thread_ != nullptr && thread_->focusedStatusId() != status->id;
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
        if (actionId == QLatin1String("post.delete") || actionId == QLatin1String("post.edit")
            || actionId == QLatin1String("post.redraft")) {
            // Own posts only — the same rule the row's menu follows.
            return signedIn() && !account_.serverAccountId.isEmpty()
                && status->account.id == account_.serverAccountId;
        }
        return signedIn();
    }
    if (actionId == QLatin1String("file.newPost")
        || actionId == QLatin1String("file.drafts")
        || actionId == QLatin1String("file.scheduled")
        || actionId == QLatin1String("file.openLink")
        || actionId == QLatin1String("account.profile")) {
        return signedIn();
    }
    if (actionId == QLatin1String("account.signOut")) {
        return signedIn() || expired_;
    }
    if (actionId == QLatin1String("account.add")) {
        // Not while a sign-in is already out in the browser.
        return storeAvailable_ && !signingIn();
    }
    if (actionId == QLatin1String("help.aboutServer")) {
        return connected();   // a guest reader has a server too
    }
    if (actionId == QLatin1String("view.refresh")) {
        return connected();
    }
    if (actionId == QLatin1String("view.back")) {
        // Something in the detail column to go back from.
        return profile_.open() || saved_.open()
            || (thread_ != nullptr
                && (!thread_->focusedStatusId().isEmpty() || thread_->loading()
                    || !thread_->error().isEmpty()));
    }
    if (actionId == QLatin1String("view.notifications")
        || actionId == QLatin1String("account.requests")
        || actionId == QLatin1String("view.catchUp")) {
        return signedIn();   // as the sidebar's Activities row
    }
    if (actionId == QLatin1String("file.newWindow") || actionId == QLatin1String("window.mini")
        || actionId == QLatin1String("edit.find")) {
        // Behind the sign-in screen there is nothing to show yet. An expired
        // account still has its feeds.
        return connected() || hasAccount();
    }
    // G83 — a feed switched off in Settings → Feeds is not in the sidebar,
    // so its menu item has nowhere to go.
    static const QHash<QString, QString> feedOf{
        {QStringLiteral("view.home"), QStringLiteral("home")},
        {QStringLiteral("view.photos"), QStringLiteral("photos")},
        {QStringLiteral("view.video"), QStringLiteral("video")},
        {QStringLiteral("view.shorts"), QStringLiteral("shorts")},
        {QStringLiteral("view.news"), QStringLiteral("news")},
        {QStringLiteral("view.audio"), QStringLiteral("audio")},
    };
    if (const auto it = feedOf.constFind(actionId); it != feedOf.constEnd()) {
        return (connected() || hasAccount()) && settings_->feedEnabled(*it);
    }
    return true;
}

QList<models::Notification> SessionController::decodeNotifications(
    const network::Response& response)
{
    QList<models::Notification> out;
    const QJsonDocument doc = response.json();
    if (doc.isArray()) {
        return models::lossyArray<models::Notification>(doc.array());
    }
    // v2 returns accounts and statuses out of band, keyed by id, so each
    // appears once however many groups reference it.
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
        auto n = models::Notification::fromGroupedJson(models::readObject(v), accounts,
                                                       statuses);
        if (n) {
            out.append(std::move(n.value()));
        }
    }
    return out;
}

void SessionController::setNotificationsError(const QString& error)
{
    if (notificationsError_ != error) {
        notificationsError_ = error;
        Q_EMIT notificationsStateChanged();
    }
}

void SessionController::refreshUnreadCount()
{
    if (notifications_ == nullptr || !signedIn()) {
        return;
    }
    if (!unreadCountAvailable_) {
        // Apple's fallback where the server has no unread_count: what the
        // loaded page holds above the marker.
        notifications_->setUnread(notificationsMarker_.isEmpty()
                                      ? 0
                                      : notifications_->countNewerThan(notificationsMarker_));
        return;
    }
    // The badge is the unread group count, capped at 99 by the server.
    client_->send(capabilities_.groupedNotifications
                      ? network::Endpoint::notifications::unreadCountV2()
                      : network::Endpoint::notifications::unreadCountV1())
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
            if (r) {
                notifications_->setUnread(r->object().value(u"count").toInt());
                return;
            }
            const int status = r.error().httpStatus;
            if (status == 404 || status == 405 || status == 501) {
                unreadCountAvailable_ = false;
                refreshUnreadCount();
            }
        }));
}

void SessionController::advanceNotificationsMarker(bool asked)
{
    if (notifications_ == nullptr || !signedIn() || (!markersLoaded_ && !asked)
        || notifications_->filter() != QLatin1String("All")) {
        return;   // a filtered list has not shown everything
    }
    const QString newest = notifications_->newestId();
    if (newest.isEmpty() || !models::isNewerId(newest, notificationsMarker_)) {
        return;
    }
    notificationsMarker_ = newest;
    if (repo_) {
        repo_->setMarker(accountId_, QStringLiteral("notifications"), newest);
    }
    notifications_->setUnread(0);
    if (!markersAvailable_) {
        return;
    }
    client_->send(Endpoint::misc::setMarkers({}, newest))
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
            if (!r && r.error().httpStatus == 404) {
                markersAvailable_ = false;
            }
            refreshUnreadCount();
        }));
}

void SessionController::markNotificationsRead()
{
    if (notifications_ == nullptr) {
        return;
    }
    advanceNotificationsMarker(true);
    // The rows stop showing as new, whatever the server's marker was.
    notifications_->setReadMarker(notifications_->newestId());
    notifications_->setUnread(0);
}

void SessionController::setNotificationsVisible(bool visible)
{
    if (notificationsVisible_ == visible) {
        return;
    }
    notificationsVisible_ = visible;
    if (visible && signedIn()) {
        refreshFollowRequests();
    }
    if (visible && notifications_ != nullptr && markersLoaded_) {
        // What was new when the list opened stays drawn as new for this
        // visit; the server's marker moves on, so the badge clears.
        notifications_->setReadMarker(notificationsMarker_);
        advanceNotificationsMarker();
    }
    Q_EMIT notificationsStateChanged();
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
    ReplyTarget target;
    target.statusId = status->id;
    target.url = status->url ? status->url->toString() : status->uri;
    target.handle = u'@' + status->account.acct;
    target.excerpt = status->hasContentWarning()
        ? tr("Content warning: %1").arg(status->spoilerText)
        : html::Parser::parseStatus(*status).plain.left(140);
    target.visibility = status->visibilityRaw.isEmpty() ? QStringLiteral("public")
                                                        : status->visibilityRaw;
    target.spoiler = status->hasContentWarning() ? status->spoilerText : QString();
    target.sensitive = status->sensitive;
    target.mentions = replyHandles(*status, {});
    return composer_->reply(target, draft);
}

// ---- Routing. 05 §5, 09 §6. -------------------------------------------------

void SessionController::setExternalUrlOpener(std::function<void(const QUrl&)> opener)
{
    openExternal_ = std::move(opener);
}

void SessionController::openExternally(const QUrl& url)
{
    if (!openExternal_) {
        return;
    }
    switch (html::linkPermission(url)) {
    case html::LinkPermission::Open:
        openExternal_(url);
        return;
    case html::LinkPermission::Ask:
        Q_EMIT externalLinkConfirmationRequested(url.toString());
        return;
    case html::LinkPermission::Never:
        Q_EMIT toast(tr("That link can't be opened from here."));
        return;
    }
}

void SessionController::confirmExternalLink(const QString& address)
{
    // Asked and agreed: still never one of the kinds that never open.
    const QUrl url(address);
    if (openExternal_ && html::linkPermission(url) == html::LinkPermission::Ask) {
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

QString SessionController::styledContent(const QString& html) const
{
    return html::Parser::parse(html).styledWithAddresses();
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
    const QString name = tag.startsWith(u'#') ? tag.mid(1) : tag;
    currentTag_ = QVariantMap{{QStringLiteral("name"), name},
                              {QStringLiteral("following"), followedTags_.contains(name, Qt::CaseInsensitive)}};
    Q_EMIT tagsChanged();
    if (!signedIn()) {
        return;
    }
    client_->send(network::Endpoint::discovery::tag(name))
        .then(this, forThisAccount([this, name](const network::Result<network::Response>& r) {
            if (!r || currentTag_.value(QStringLiteral("name")).toString() != name) {
                return;
            }
            const QJsonObject o = r->object();
            int uses = 0;
            int people = 0;
            for (const QJsonValue& day : o.value(u"history").toArray()) {
                uses += day.toObject().value(u"uses").toString().toInt();
                people += day.toObject().value(u"accounts").toString().toInt();
            }
            currentTag_[QStringLiteral("following")] = o.value(u"following").toBool();
            currentTag_[QStringLiteral("uses")] = uses;
            currentTag_[QStringLiteral("people")] = people;
            Q_EMIT tagsChanged();
        }));
}

void SessionController::followTag(const QString& name, bool on)
{
    if (!signedIn() || name.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::discovery::followTag(name, on))
        .then(this, forThisAccount([this, name, on](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT toast(on ? tr("Couldn't follow #%1").arg(name)
                                : tr("Couldn't unfollow #%1").arg(name));
                return;
            }
            if (currentTag_.value(QStringLiteral("name")).toString() == name) {
                currentTag_[QStringLiteral("following")] = on;
            }
            refreshFollowedTags();
        }));
}

void SessionController::refreshFollowedTags()
{
    if (!signedIn()) {
        followedTags_.clear();
        Q_EMIT tagsChanged();
        return;
    }
    client_->send(network::Endpoint::discovery::followedTags())
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
            if (!r) {
                return;
            }
            QStringList tags;
            for (const QJsonValue& v : r->array()) {
                tags.append(v.toObject().value(u"name").toString());
            }
            followedTags_ = tags;
            Q_EMIT tagsChanged();
        }));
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
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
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
        }));
}

void SessionController::refreshPoll(const QString& pollId)
{
    if (pollId.isEmpty() || !connected()) {
        return;
    }
    client_->send(network::Endpoint::polls::fetch(pollId))
        .then(this, forThisAccount([this](const network::Result<network::Response>& r) {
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
        }));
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

// ---- G64: follow requests. ------------------------------------------------

void SessionController::refreshFollowRequests()
{
    if (!signedIn() || followRequests_.loading()) {
        return;
    }
    followRequests_.load(Endpoint::misc::followRequests());
}

QString SessionController::appealUrl(const QString& warningId) const
{
    if (warningId.isEmpty() || apiBase_.isEmpty()
        || capabilities_.softwareName.compare(QLatin1String("mastodon"), Qt::CaseInsensitive) != 0) {
        return {};
    }
    return apiBase_.resolved(QUrl(QStringLiteral("disputes/strikes/") + warningId)).toString();
}

void SessionController::acceptFollowRequest(const QString& accountId)
{
    answerFollowRequest(accountId, true);
}

void SessionController::rejectFollowRequest(const QString& accountId)
{
    answerFollowRequest(accountId, false);
}

void SessionController::answerFollowRequest(const QString& accountId, bool accept)
{
    if (!signedIn() || accountId.isEmpty()) {
        return;
    }
    models::Account person;
    const int row = followRequests_.takeAccount(accountId, &person);
    const auto say = [this, accountId](const QString& answer) {
        if (notifications_ != nullptr) {
            notifications_->setRequestAnswer(accountId, answer);
        }
    };
    say(QStringLiteral("sending"));
    const QString account = account_.id;
    client_->send(accept ? Endpoint::misc::authorizeFollowRequest(accountId)
                         : Endpoint::misc::rejectFollowRequest(accountId))
        .then(this, [this, account, accept, row, person, say](
                        const network::Result<network::Response>& r) {
            if (account_.id != account) {
                return;
            }
            if (!r) {
                // Back where it was, and the reason said: a request believed
                // answered while still waiting is the failure to avoid.
                if (row >= 0) {
                    followRequests_.insertAccount(row, person);
                }
                say({});
                Q_EMIT toast(accept ? tr("Failed to accept the follow request")
                                    : tr("Failed to reject the follow request"));
                return;
            }
            say(accept ? QStringLiteral("accepted") : QStringLiteral("declined"));
            Q_EMIT toast(accept ? tr("Follow request accepted")
                                : tr("Follow request rejected"));
        });
}

void SessionController::openGroupAccounts(const QString& groupKey)
{
    if (!signedIn() || groupKey.isEmpty()) {
        return;
    }
    if (interactionsKind_ != QLatin1String("group") || interactionsStatusId_ != groupKey
        || interactions_.rowCount() == 0) {
        interactionsKind_ = QStringLiteral("group");
        interactionsStatusId_ = groupKey;
        interactions_.load(Endpoint::notifications::groupAccounts(groupKey));
        Q_EMIT interactionsChanged();
    }
    Q_EMIT interactionsRequested();
}

QString SessionController::openThreadId() const
{
    return thread_ != nullptr ? thread_->focusedStatusId() : QString();
}

void SessionController::disconnectFromServer()
{
    // A guest leaving the server it was reading: back to the sign-in screen.
    if (hasAccount()) {
        return;
    }
    showNoAccount();
    setState(State::Idle, {});
}

}  // namespace aloha::ui
