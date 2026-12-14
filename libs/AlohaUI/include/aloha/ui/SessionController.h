// SPDX-License-Identifier: MIT
#pragma once

// 01 §4 — one AppEnvironment is the composition root. This is its first half:
// the per-account services, created and destroyed with the account.

#include "aloha/intelligence/ServerTranslationService.h"
#include "aloha/network/ApiClient.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/network/OAuthFlow.h"
#include "aloha/network/ServerProbe.h"
#include "aloha/network/StreamingClient.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/BreakReminderClock.h"
#include "aloha/ui/BreakReminderPreference.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/ConversationsModel.h"
#include "aloha/ui/EndpointFeed.h"
#include "aloha/ui/FeedController.h"
#include "aloha/ui/ListsModel.h"
#include "aloha/ui/ModerationController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/ProfileController.h"
#include "aloha/ui/SearchController.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QObject>
#include <QTimer>

namespace aloha::design {
class DesignTokens;
}

namespace aloha::ui {

class SessionController : public QObject {
    Q_OBJECT

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString serverName READ serverName NOTIFY stateChanged)
    Q_PROPERTY(QString apiBase READ apiBase NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(QStringList attempted READ attempted NOTIFY stateChanged)
    Q_PROPERTY(bool storeAvailable READ storeAvailable CONSTANT)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY stateChanged)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY stateChanged)
    Q_PROPERTY(QString handle READ handle NOTIFY stateChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY stateChanged)
    Q_PROPERTY(QString timelineName READ timelineName NOTIFY stateChanged)
    Q_PROPERTY(QString credentialStore READ credentialStore CONSTANT)
    Q_PROPERTY(FeedController* photos READ photos CONSTANT)
    Q_PROPERTY(FeedController* video  READ video  CONSTANT)
    Q_PROPERTY(FeedController* shorts READ shorts CONSTANT)
    Q_PROPERTY(FeedController* audio  READ audio  CONSTANT)
    Q_PROPERTY(FeedController* news   READ news   CONSTANT)

    // 05 §6–§12 — the surfaces the shell routes to. Each is owned here
    // because each is per-account and dies with the account.
    Q_PROPERTY(ProfileController* profile READ profile CONSTANT)
    Q_PROPERTY(SearchController* search READ search CONSTANT)
    Q_PROPERTY(ModerationController* moderation READ moderation CONSTANT)
    Q_PROPERTY(SettingsController* settings READ settings CONSTANT)
    Q_PROPERTY(EndpointFeed* saved READ saved CONSTANT)
    Q_PROPERTY(ConversationsModel* conversations READ conversations CONSTANT)
    Q_PROPERTY(ListsModel* lists READ lists CONSTANT)
    /// 05 §12 — the break reminder. One clock for the app; its limit is the
    /// active account's own choice, handed over on every account change.
    Q_PROPERTY(BreakReminderClock* breakReminder READ breakReminder CONSTANT)
    /// 05 §10 — the person's chosen length for it, from their server where
    /// it keeps one and from this device otherwise.
    Q_PROPERTY(BreakReminderPreference* breakReminderPreference
                   READ breakReminderPreference CONSTANT)

    /// 08 §2 — what the sync indicator reads. Against Nextcloud Social this
    /// is permanently "polling", and says so rather than showing a dead
    /// live indicator.
    Q_PROPERTY(QString syncText READ syncText NOTIFY syncChanged)
    Q_PROPERTY(bool live READ live NOTIFY syncChanged)
    /// 10 §4 — hidden entirely where the server has no provider.
    Q_PROPERTY(bool translationAvailable READ translationAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString selfAccountId READ selfAccountId NOTIFY stateChanged)

public:
    enum class State { Idle, Probing, Connected, Failed, SigningIn };
    Q_ENUM(State)

    SessionController(TimelineModel* model, ThreadModel* thread,
                      ComposerController* composer, NotificationModel* notifications,
                      design::DesignTokens* tokens = nullptr,
                      QObject* parent = nullptr);
    ~SessionController() override;

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] QString statusText() const { return statusText_; }
    [[nodiscard]] QString serverName() const { return serverName_; }
    [[nodiscard]] QString apiBase() const { return apiBase_.toString(); }
    [[nodiscard]] bool busy() const { return state_ == State::Probing; }
    [[nodiscard]] bool connected() const { return state_ == State::Connected; }
    [[nodiscard]] QStringList attempted() const { return attempted_; }
    /// False when no writable location was found. The timeline still works;
    /// it just does not survive a restart, and the UI says so.
    [[nodiscard]] bool storeAvailable() const { return storeAvailable_; }
    [[nodiscard]] bool signedIn() const { return !token_.isEmpty(); }
    [[nodiscard]] bool signingIn() const { return state_ == State::SigningIn; }
    [[nodiscard]] QString handle() const { return account_.handle; }
    [[nodiscard]] QString displayName() const { return account_.displayName; }
    /// "Home" when signed in, "Federated" when reading anonymously — the two
    /// are different feeds and the UI must not imply otherwise.
    [[nodiscard]] QString timelineName() const;
    [[nodiscard]] QString credentialStore() const;
    [[nodiscard]] QNetworkAccessManager* networkAccessManager() const;
    [[nodiscard]] FeedController* photos() { return feed(models::FeedMode::Photos); }
    [[nodiscard]] FeedController* video()  { return feed(models::FeedMode::Video); }
    [[nodiscard]] FeedController* shorts() { return feed(models::FeedMode::Shorts); }
    [[nodiscard]] FeedController* audio()  { return feed(models::FeedMode::Audio); }
    [[nodiscard]] FeedController* news()   { return feed(models::FeedMode::News); }
    [[nodiscard]] ProfileController* profile() { return &profile_; }
    [[nodiscard]] SearchController* search() { return &search_; }
    [[nodiscard]] ModerationController* moderation() { return &moderation_; }
    [[nodiscard]] SettingsController* settings() { return settings_; }
    [[nodiscard]] EndpointFeed* saved() { return &saved_; }
    [[nodiscard]] ConversationsModel* conversations() { return &conversations_; }
    [[nodiscard]] ListsModel* lists() { return &lists_; }
    [[nodiscard]] BreakReminderClock* breakReminder() { return breakReminder_; }
    [[nodiscard]] BreakReminderPreference* breakReminderPreference()
    {
        return breakReminderPreference_;
    }
    [[nodiscard]] QString syncText() const;
    [[nodiscard]] bool live() const;
    [[nodiscard]] bool translationAvailable() const;
    [[nodiscard]] QString selfAccountId() const { return account_.serverAccountId; }
    [[nodiscard]] network::MediaUploader* uploader() { return uploader_; }

    /// Runs 03 §2's discovery and then loads a timeline. Unauthenticated, so
    /// it reads the public timeline: enough to prove discovery, the client,
    /// the store and the model end to end without an OAuth round trip.
    Q_INVOKABLE void connectToServer(const QString& typed);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadOlder();
    Q_INVOKABLE void disconnectFromServer();
    /// 03 §4 — opens the person's own browser and waits on loopback.
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void signOut();

    /// 05 §5 — fetches /context and renders ancestors, the focused status and
    /// descendants. The focused status is already in hand, so the thread
    /// paints before the request returns.
    Q_INVOKABLE void openThread(const QString& statusId);
    Q_INVOKABLE void closeThread();

    /// Optimistic, reconciled against the server's reply — 08 §8 rule 5.
    Q_INVOKABLE void toggleFavourite(int row);
    Q_INVOKABLE void toggleReblog(int row);
    /// Opens the composer as a reply to a row, carrying the parent's handle,
    /// an excerpt and its visibility so 07 §3's clamp can apply.
    Q_INVOKABLE void replyToRow(int row);
    /// 05 §7 — v2 grouped where the capability is present, v1 otherwise.
    Q_INVOKABLE void refreshNotifications();

    /// 05 §5 — a link in a post routes here rather than to a browser. The
    /// parser resolved the target at parse time, so this takes the resolved
    /// href rather than re-parsing one.
    Q_INVOKABLE void activateLink(const QString& href, const QString& kind);
    Q_INVOKABLE void openProfile(const QString& accountId);
    Q_INVOKABLE void openHashtag(const QString& tag);
    /// 10 §4 — translate a status in place, with an undo.
    Q_INVOKABLE void translateStatus(const QString& statusId);
    Q_INVOKABLE void undoTranslation(const QString& statusId);
    /// 11 §2 — opens the report sheet for the author of a row.
    Q_INVOKABLE void reportRow(int row);
    /// 05 §4 — the poll a status carries. Indices into its option list.
    Q_INVOKABLE void voteInPoll(const QString& pollId, const QList<int>& choices);

    /// Loads whatever is cached for this account before any network call, so
    /// a reconnect paints instantly — 01 §6.
    void loadFromCache();

Q_SIGNALS:
    void stateChanged();
    void syncChanged();
    /// 10 §4 — the shell replaces the body in place and shows the
    /// attribution line.
    void statusTranslated(const QString& statusId, const QString& content,
                          const QString& attribution);
    void translationFailed(const QString& statusId, const QString& reason);
    void toast(const QString& message);

private:
    void setState(State, const QString& text);
    void fetch(bool atHead);

    [[nodiscard]] FeedController* feed(models::FeedMode);
    void configureFeeds();

    void adoptAccount(const store::StoredAccount&, const QString& token);
    void restoreLastAccount();
    /// Called on every account change: hands the new client to everything
    /// that holds one, so nothing is left pointing at the previous server.
    void rewireForAccount();
    void startSync();
    void stopSync();

    TimelineModel* model_ = nullptr;
    ThreadModel* thread_ = nullptr;
    ComposerController* composer_ = nullptr;
    NotificationModel* notifications_ = nullptr;
    QHash<models::FeedMode, FeedController*> feeds_;
    std::unique_ptr<store::Database> db_;
    std::unique_ptr<store::TimelineRepository> repo_;
    std::unique_ptr<store::AccountRepository> accounts_;
    network::OAuthFlow* oauth_ = nullptr;
    network::MediaUploader* uploader_ = nullptr;
    network::StreamingClient* streaming_ = nullptr;
    intelligence::ServerTranslationService* translation_ = nullptr;
    design::DesignTokens* tokens_ = nullptr;
    SettingsController* settings_ = nullptr;
    BreakReminderClock* breakReminder_ = nullptr;
    BreakReminderPreference* breakReminderPreference_ = nullptr;
    ProfileController profile_;
    SearchController search_;
    ModerationController moderation_;
    EndpointFeed saved_;
    ConversationsModel conversations_;
    ListsModel lists_;
    QTimer pollTimer_;
    store::StoredAccount account_;
    QString token_;
    network::ApiClient* client_ = nullptr;
    network::ServerProbe* probe_ = nullptr;

    State   state_ = State::Idle;
    QString statusText_;
    QString serverName_;
    QUrl    apiBase_;
    QStringList attempted_;
    QString accountId_ = QStringLiteral("local-public");
    QString timelineKey_ = QStringLiteral("public:federated");
    models::ServerCapabilities capabilities_;
    /// 11 §2 — the server's own rules, for the report sheet's "violation"
    /// category. Read from the instance document, not fetched separately.
    QVariantList serverRules_;
    bool fetching_ = false;
    bool storeAvailable_ = false;
    QString storeError_;
};

}  // namespace aloha::ui
