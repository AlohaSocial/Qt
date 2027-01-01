// SPDX-License-Identifier: GPL-3.0-or-later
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
#include "aloha/store/DraftRepository.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/AccountsModel.h"
#include "aloha/ui/AnnouncementsModel.h"
#include "aloha/ui/BreakReminderClock.h"
#include "aloha/ui/BreakReminderPreference.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/ConversationsModel.h"
#include "aloha/ui/EditHistoryModel.h"
#include "aloha/ui/EndpointFeed.h"
#include "aloha/ui/FeedController.h"
#include "aloha/ui/ListsModel.h"
#include "aloha/ui/ChatController.h"
#include "aloha/ui/MediaSession.h"
#include "aloha/ui/NextcloudConnection.h"
#include "aloha/ui/AccountBackup.h"
#include "aloha/ui/GettingStartedController.h"
#include "aloha/ui/ServerPages.h"
#include "aloha/ui/StoriesController.h"
#include "aloha/ui/SyncScheduler.h"
#include "aloha/ui/FiltersController.h"
#include "aloha/ui/NotificationPolicyController.h"
#include "aloha/ui/ModerationController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/ProfileController.h"
#include "aloha/ui/ProfileEditor.h"
#include "aloha/ui/SafetyPledge.h"
#include "aloha/ui/SearchController.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/ServerFinder.h"
#include "aloha/ui/SignInController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <functional>
#include <optional>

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
    /// What the person should know about the posts kept on this computer: a
    /// damaged file was replaced, the disk is full, a newer version wrote
    /// it. Empty when all is well, or once dismissed.
    Q_PROPERTY(QString storeNotice READ storeNotice NOTIFY storeNoticeChanged)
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
    /// G78 — the person's filters.
    Q_PROPERTY(FiltersController* filters READ filters CONSTANT)
    /// G69 — the notification policy and filtered requests.
    Q_PROPERTY(NotificationPolicyController* notificationPolicy READ notificationPolicy CONSTANT)
    Q_PROPERTY(SettingsController* settings READ settings CONSTANT)
    Q_PROPERTY(EndpointFeed* saved READ saved CONSTANT)
    /// G75 — the hashtag open in the saved-feed pane: {name, following,
    /// uses (last 7 days), people}; empty when none is open.
    Q_PROPERTY(QVariantMap currentTag READ currentTag NOTIFY tagsChanged)
    Q_PROPERTY(QStringList followedTags READ followedTags NOTIFY tagsChanged)
    Q_PROPERTY(ConversationsModel* conversations READ conversations CONSTANT)
    /// G70 — the conversation open as a chat.
    Q_PROPERTY(ChatController* chat READ chat CONSTANT)
    /// G22, G112 — what is playing, for the system's media controls.
    Q_PROPERTY(MediaSession* media READ media CONSTANT)
    /// G19, G55 — 24-hour stories, where the server has them.
    Q_PROPERTY(StoriesController* stories READ stories CONSTANT)
    /// A new account's first steps, offered once.
    Q_PROPERTY(GettingStartedController* gettingStarted READ gettingStarted CONSTANT)
    /// G102 — the Nextcloud underneath, when the person connects it.
    Q_PROPERTY(NextcloudConnection* nextcloud READ nextcloud CONSTANT)
    Q_PROPERTY(bool nextcloudLoginAvailable READ nextcloudLoginAvailable NOTIFY nextcloudLoginChanged)
    /// What only Nextcloud Social has: its pages ask through this.
    Q_PROPERTY(ServerPages* pages READ pages CONSTANT)
    /// The account's backup into its Nextcloud Files (social#3247).
    Q_PROPERTY(AccountBackup* backup READ backup CONSTANT)
    /// G27 — Catch up: what arrived in My Feed since you last read it.
    Q_PROPERTY(TimelineModel* catchUpModel READ catchUpModel CONSTANT)
    /// G26 — the pinned feed showing in place of My Feed.
    Q_PROPERTY(EndpointFeed* pinnedFeed READ pinnedFeed CONSTANT)
    /// G20 — videos started and not finished, newest first:
    /// [{statusId, url, title, author, preview, position, duration}]
    Q_PROPERTY(QVariantList continueWatching READ continueWatching NOTIFY watchingChanged)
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
    /// G34 — the server takes emoji reactions.
    Q_PROPERTY(bool reactionsAvailable READ reactionsAvailable NOTIFY stateChanged)
    /// G77 — the server keeps collections of posts.
    Q_PROPERTY(bool collectionsAvailable READ collectionsAvailable NOTIFY stateChanged)
    /// G94 — the account may moderate (its role: administrator, manage
    /// reports or manage users).
    Q_PROPERTY(bool canModerate READ canModerate NOTIFY stateChanged)
    Q_PROPERTY(QString selfAccountId READ selfAccountId NOTIFY stateChanged)
    /// 03 §5 — the server refused this account's token. The account, its
    /// row and its cache are kept; the shell shows a banner offering to sign
    /// in again.
    Q_PROPERTY(bool sessionExpired READ sessionExpired NOTIFY stateChanged)
    /// 09 §6 — true while an Open Link… address is being looked up.
    Q_PROPERTY(bool openingAddress READ openingAddress NOTIFY openingAddressChanged)
    /// G37 — the versions of the post whose history is open.
    Q_PROPERTY(EditHistoryModel* editHistory READ editHistory CONSTANT)
    /// G38 — who liked or boosted the post whose list is open.
    Q_PROPERTY(AccountListModel* interactions READ interactions CONSTANT)
    /// "favourites" or "boosts".
    Q_PROPERTY(QString interactionsKind READ interactionsKind NOTIFY interactionsChanged)
    Q_PROPERTY(QString interactionsStatusId READ interactionsStatusId
                   NOTIFY interactionsChanged)
    /// G30 — the thread's reply field is sending.
    Q_PROPERTY(bool quickReplySending READ quickReplySending NOTIFY quickReplyChanged)

    // ---- Batch 3: a feed that behaves like a timeline. -------------------
    /// G12 — whose posts My Feed shows: "home", "local" or "federated".
    Q_PROPERTY(QString source READ source NOTIFY sourceChanged)
    /// [{key, name, description}], as FeedController::sourceChoicesFor.
    Q_PROPERTY(QVariantList sourceChoices READ sourceChoices NOTIFY stateChanged)
    /// G14 — posts that arrived while the reader was not at the top, held
    /// behind "N new posts".
    Q_PROPERTY(int newPostsCount READ newPostsCount NOTIFY newPostsChanged)
    /// Written by the list: whether its top row is in view. New posts that
    /// arrive then join at once rather than waiting behind the pill.
    Q_PROPERTY(bool readingAtTop READ readingAtTop WRITE setReadingAtTop
                   NOTIFY newPostsChanged)
    /// The gap being loaded, or empty.
    Q_PROPERTY(QString fillingGap READ fillingGap NOTIFY timelineStateChanged)
    /// The last refresh failed without reaching the server: what shows is
    /// the cache.
    Q_PROPERTY(bool offline READ offline NOTIFY timelineStateChanged)
    /// There is nothing older to load.
    Q_PROPERTY(bool timelineExhausted READ timelineExhausted NOTIFY timelineStateChanged)
    /// A My Feed page is on its way.
    Q_PROPERTY(bool timelineLoading READ timelineLoading NOTIFY timelineStateChanged)
    /// Why Activities could not be read, "" when they were.
    Q_PROPERTY(QString notificationsError READ notificationsError NOTIFY notificationsStateChanged)
    /// G68 — an older page of notifications is on its way; and whether
    /// there is any more to ask for.
    Q_PROPERTY(bool notificationsLoading READ notificationsLoading
                   NOTIFY notificationsStateChanged)
    Q_PROPERTY(bool notificationsExhausted READ notificationsExhausted
                   NOTIFY notificationsStateChanged)
    /// G17 — the server's announcements.
    Q_PROPERTY(AnnouncementsModel* announcements READ announcements CONSTANT)
    /// G15 — written by the shell while the Activities list is on screen.
    /// Opening it moves the server's notifications marker to the newest
    /// one (the badge clears), while the rows that were new stay drawn as
    /// new until "Mark all as read" or the next visit.
    Q_PROPERTY(bool notificationsVisible READ notificationsVisible
                   WRITE setNotificationsVisible NOTIFY notificationsStateChanged)

    // ---- Batch 4: notifications and presence. ----------------------------
    /// G64 — the people waiting for an answer, shown at the top of
    /// Activities as the web app shows them.
    Q_PROPERTY(AccountListModel* followRequests READ followRequests CONSTANT)
    Q_PROPERTY(int followRequestCount READ followRequestCount NOTIFY followRequestsChanged)

    // ---- Batch 5: accounts and profiles. -----------------------------------
    /// G04 — every account on this computer, the active one marked.
    Q_PROPERTY(AccountsModel* accounts READ accounts CONSTANT)
    /// G06 — the sign-in screen: the first account, another one, or an
    /// expired one again.
    Q_PROPERTY(SignInController* signInFlow READ signInFlow CONSTANT)
    /// 03 §10 — the Aloha Directory's servers, for somebody without an account.
    Q_PROPERTY(ServerFinder* serverFinder READ serverFinder CONSTANT)
    /// G95 — "Before you start".
    Q_PROPERTY(SafetyPledge* pledge READ pledge CONSTANT)
    /// G58 — Edit profile.
    Q_PROPERTY(ProfileEditor* profileEditor READ profileEditor CONSTANT)
    Q_PROPERTY(QString avatarUrl READ avatarUrl NOTIFY stateChanged)
    /// Signed in, or expired: an account is showing.
    Q_PROPERTY(bool hasAccount READ hasAccount NOTIFY stateChanged)
    /// The last My Feed refresh was refused (not offline): the reason.
    Q_PROPERTY(QString timelineError READ timelineError NOTIFY timelineStateChanged)

public:
    enum class State { Idle, Probing, Connected, Failed, SigningIn };
    Q_ENUM(State)

    SessionController(TimelineModel* model, ThreadModel* thread,
                      ComposerController* composer, NotificationModel* notifications,
                      design::DesignTokens* tokens = nullptr,
                      QNetworkAccessManager* network = nullptr,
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
    [[nodiscard]] QString storeNotice() const { return storeNotice_; }
    Q_INVOKABLE void dismissStoreNotice();
    [[nodiscard]] bool timelineExhausted() const { return timelineExhausted_; }
    /// For tests: when the server is asked for news, and what brings it.
    [[nodiscard]] SyncScheduler* scheduler() { return &scheduler_; }
    [[nodiscard]] network::StreamingClient* streaming() { return streaming_; }
    /// 04 §4 — checks and prunes the cache on a worker. Runs by itself a
    /// minute after the start.
    void maintainStore();
    [[nodiscard]] bool signedIn() const { return !token_.isEmpty(); }
    [[nodiscard]] bool signingIn() const;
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
    [[nodiscard]] FiltersController* filters() { return &filters_; }
    [[nodiscard]] NotificationPolicyController* notificationPolicy() { return &notificationPolicy_; }
    [[nodiscard]] SettingsController* settings() { return settings_; }
    [[nodiscard]] EndpointFeed* saved() { return &saved_; }
    [[nodiscard]] ConversationsModel* conversations() { return &conversations_; }
    [[nodiscard]] ChatController* chat() { return &chat_; }
    [[nodiscard]] MediaSession* media() { return &media_; }
    [[nodiscard]] StoriesController* stories() { return &stories_; }
    [[nodiscard]] GettingStartedController* gettingStarted() { return &gettingStarted_; }
    [[nodiscard]] NextcloudConnection* nextcloud() { return nextcloud_; }
    [[nodiscard]] AccountBackup* backup() { return &backup_; }
    [[nodiscard]] ServerPages* pages() { return &pages_; }
    [[nodiscard]] TimelineModel* catchUpModel() { return &catchUp_; }
    [[nodiscard]] EndpointFeed* pinnedFeed() { return &pinned_; }
    /// G26 — one of settings.pinnedFeeds, shown in the pinned feed.
    Q_INVOKABLE void showPinned(const QVariantMap& feed);
    /// G27 — fills catchUpModel with My Feed's posts newer than where this
    /// visit began: `sort` newest | replies | boosts; `person` an account id
    /// or empty; `kind` "" | text | photo | video | link. Answers {total,
    /// shown, people: [{id, name, count}]}.
    Q_INVOKABLE QVariantMap catchUp(const QString& sort, const QString& person, const QString& kind);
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
    [[nodiscard]] bool sessionExpired() const { return expired_; }
    [[nodiscard]] bool openingAddress() const { return openingAddress_; }
    [[nodiscard]] bool quickReplySending() const { return quickReplySending_; }
    [[nodiscard]] EditHistoryModel* editHistory() { return &editHistory_; }
    [[nodiscard]] AccountListModel* interactions() { return &interactions_; }
    [[nodiscard]] QString interactionsKind() const { return interactionsKind_; }
    [[nodiscard]] QString interactionsStatusId() const { return interactionsStatusId_; }
    [[nodiscard]] network::MediaUploader* uploader() { return postingUploader_; }
    [[nodiscard]] network::ApiClient* postingClient() { return postingClient_; }
    [[nodiscard]] QString source() const { return source_; }
    [[nodiscard]] QVariantList sourceChoices() const;
    [[nodiscard]] int newPostsCount() const { return static_cast<int>(held_.size()); }
    [[nodiscard]] bool readingAtTop() const { return readingAtTop_; }
    void setReadingAtTop(bool);
    [[nodiscard]] QString fillingGap() const { return fillingGap_; }
    [[nodiscard]] bool offline() const { return offline_; }
    [[nodiscard]] bool timelineLoading() const { return fetching_; }
    [[nodiscard]] bool notificationsLoading() const { return notificationsLoading_; }
    [[nodiscard]] bool notificationsExhausted() const { return notificationsExhausted_; }
    [[nodiscard]] AnnouncementsModel* announcements() { return &announcements_; }
    [[nodiscard]] bool notificationsVisible() const { return notificationsVisible_; }
    void setNotificationsVisible(bool);
    [[nodiscard]] AccountListModel* followRequests() { return &followRequests_; }
    [[nodiscard]] AccountsModel* accounts() { return &accountsModel_; }
    [[nodiscard]] SignInController* signInFlow() { return signInFlow_; }
    [[nodiscard]] ServerFinder* serverFinder() { return serverFinder_; }
    [[nodiscard]] SafetyPledge* pledge() { return &pledge_; }
    [[nodiscard]] ProfileEditor* profileEditor() { return &profileEditor_; }
    [[nodiscard]] QString avatarUrl() const { return account_.avatarUrl; }
    [[nodiscard]] QString notificationsError() const { return notificationsError_; }
    [[nodiscard]] bool hasAccount() const { return signedIn() || expired_; }
    [[nodiscard]] QString timelineError() const { return timelineError_; }

    // ---- G04: several accounts. -------------------------------------------
    /// Shows another account: its cached My Feed at once, then a refresh.
    /// What the previous one had open closes; its read marker is sent.
    Q_INVOKABLE void switchAccount(const QString& localId);
    /// ⌃⌘1–9 (Ctrl+Shift+1–9 off macOS): the account at that row.
    Q_INVOKABLE void switchToAccountAt(int row);
    /// Asks first: removeAccountConfirmationRequested.
    Q_INVOKABLE void requestRemoveAccount(const QString& localId);
    /// Signs an account out: its sign-in is revoked on its server and
    /// everything this computer kept for it — token, cache, settings — is
    /// deleted. Removing the one showing shows the next, or the sign-in
    /// screen when it was the last.
    Q_INVOKABLE void removeAccount(const QString& localId);
    /// G04 — an expired account (the one showing when empty) through its
    /// own server's approval page again; the shell shows the sign-in.
    Q_INVOKABLE void signInAgain(const QString& localId = {});
    /// Account → Add Account…: the sign-in screen, for another account.
    /// The one showing stays until the new one has signed in.
    Q_INVOKABLE void addAccount();
    /// G06 — reads the server the sign-in screen found without signing in.
    Q_INVOKABLE void lookAround();
    /// Where a finished sign-in lands: the account is added (or, signed in
    /// again, updated) and shown.
    void adoptSignIn(const SignInResult&);
    [[nodiscard]] int followRequestCount() const { return followRequests_.rowCount(); }

    // ---- What the desktop integration reads (G65, G66, G114). ------------
    /// The notifications read marker as last known, and whether the
    /// server's has been read yet (or found missing).
    [[nodiscard]] QString notificationsMarker() const { return notificationsMarker_; }
    [[nodiscard]] bool notificationsMarkerKnown() const { return markersLoaded_; }
    /// The signed-in account's local id, its handle, and when this
    /// computer first signed in to it.
    [[nodiscard]] QString accountKey() const { return signedIn() ? accountId_ : QString(); }
    [[nodiscard]] QDateTime accountAddedAt() const { return account_.addedAt; }
    /// The cache, or null where no store could be opened.
    [[nodiscard]] store::TimelineRepository* repository() const { return repo_.get(); }
    [[nodiscard]] store::AccountRepository* accountRepository() const { return accounts_.get(); }
    [[nodiscard]] store::DraftRepository* draftRepository() const { return drafts_.get(); }
    /// What a button on a desktop notification did, shown here too when it
    /// was this account's: the post, the answer, the activities read.
    void adoptStatusOf(const QString& accountId, const models::Status& fresh);
    void noteReplySent(const QString& accountId, const QString& parentId);
    void noteNotificationsRead(const QString& accountId, const QString& newestId);
    /// Whether that account has read up to there already, or further.
    [[nodiscard]] bool readNotificationsUpTo(const QString& accountId, const QString& id) const;
    /// The post whose thread is open, or empty.
    [[nodiscard]] QString openThreadId() const;

    /// G64 — reads the follow requests again.
    Q_INVOKABLE void refreshFollowRequests();
    /// G64 — answers a request. The person leaves the list at once and comes
    /// back, with the reason said, if the server refuses.
    Q_INVOKABLE void acceptFollowRequest(const QString& accountId);
    Q_INVOKABLE void rejectFollowRequest(const QString& accountId);
    /// G67 — everyone in a grouped activity, into `interactions`, shown in
    /// the same dialog as "Liked by" under "Everyone in this activity".
    Q_INVOKABLE void openGroupAccounts(const QString& groupKey);

    /// G12 — switches My Feed's source: its cache shows at once, then a
    /// refresh. Remembered per account.
    Q_INVOKABLE void setSource(const QString& source);
    /// G14 — lets the held posts in; the list then scrolls to the top.
    Q_INVOKABLE void showNewPosts();
    /// G14 — loads the posts in a gap: the page below the post above it.
    Q_INVOKABLE void loadGap(const QString& gapId);
    /// G15 — the post at the top of the reader's view (its timeline id). The
    /// home read marker follows it forward, never back, a few seconds after
    /// scrolling settles.
    Q_INVOKABLE void markReadUpTo(const QString& entryId);
    /// Sends a pending marker now rather than when its timer fires — when
    /// the window goes to the background.
    Q_INVOKABLE void flushMarkers();
    /// G68 — the next page of notifications, below the oldest shown.
    Q_INVOKABLE void loadOlderNotifications();
    /// G68 — "Mark all as read": the notifications marker moves to the
    /// newest one, the badge clears and the rows stop showing as new.
    Q_INVOKABLE void markNotificationsRead();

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
    /// Asks again for the thread that could not be loaded.
    Q_INVOKABLE void retryThread();
    Q_INVOKABLE void closeThread();

    // ---- The thread's reply field. G30. ----------------------------------
    // A reply one sentence long, sent without opening the composer, by the
    // composer's rules: every account the post names is addressed (not the
    // reader), the reply is as private as the post, the post's content
    // warning is carried over, and the server's character limit holds.
    /// What would be sent for `typed`: the mentions the words do not
    /// already name, then the words.
    Q_INVOKABLE [[nodiscard]] QString quickReplyText(const QString& statusId,
                                                     const QString& typed);
    /// Characters left, counted as the composer counts them.
    Q_INVOKABLE [[nodiscard]] int quickReplyRemaining(const QString& statusId,
                                                      const QString& typed);
    /// Answers with quickReplySent, or quickReplyFailed with the words kept.
    Q_INVOKABLE void sendQuickReply(const QString& statusId, const QString& typed);
    /// The composer, addressed, carrying what was typed.
    Q_INVOKABLE void expandQuickReply(const QString& statusId, const QString& typed);

    /// G32 — a row that has only its quoted post's id asks for the post.
    Q_INVOKABLE void loadQuote(const QString& statusId);

    // ---- Post actions, by status id. 05 §4. ------------------------------
    // Every list — Home, the modes, a profile, a saved feed, search results,
    // the open thread — acts through these, addressed by the id of the post
    // the row shows (the boosted post, for a boost). Each is optimistic and
    // reconciled against the server's reply (08 §8 rule 5), and the change
    // is applied to every list currently showing that post, so a post liked
    // in a profile is liked in Home too.
    Q_INVOKABLE void toggleFavourite(const QString& statusId);
    /// Asks first when Settings → Reading → Ask before boosting is on: the
    /// shell gets boostConfirmationRequested and answers with confirmBoost.
    /// Undoing a boost never asks.
    Q_INVOKABLE void toggleBoost(const QString& statusId);
    Q_INVOKABLE void confirmBoost(const QString& statusId);
    Q_INVOKABLE void toggleBookmark(const QString& statusId);
    [[nodiscard]] bool reactionsAvailable() const { return signedIn() && capabilities_.emojiReactions; }
    [[nodiscard]] bool collectionsAvailable() const { return signedIn() && capabilities_.collections; }
    Q_INVOKABLE void showCollections() { Q_EMIT collectionsRequested(); }
    Q_INVOKABLE void showBluesky() { Q_EMIT blueskyRequested(); }
    [[nodiscard]] bool canModerate() const { return signedIn() && (rolePermissions_ & (0x1 | 0x10 | 0x400)) != 0; }
    /// Where a moderator's warning is appealed: Mastodon's page for it on the
    /// account's own server. Empty elsewhere, which has none.
    Q_INVOKABLE [[nodiscard]] QString appealUrl(const QString& warningId) const;
    Q_INVOKABLE void showModeration() { Q_EMIT moderationRequested(); }
    /// G94 — signs in again asking for admin:read and admin:write as well.
    Q_INVOKABLE void allowModeration();
    /// G11 — like, boost or bookmark a post as another account on this
    /// computer: the post is looked up on that account's server first
    /// (search, resolve), then acted on there. `action`: favourite, reblog,
    /// bookmark.
    Q_INVOKABLE void actAs(const QString& localAccountId, const QString& statusId, const QString& action);
    Q_INVOKABLE void chooseActAs(const QString& statusId) { Q_EMIT actAsRequested(statusId); }
    Q_INVOKABLE void addToCollection(const QString& statusId) { Q_EMIT collectionPickerRequested(statusId); }
    /// G34 — adds the reaction, or takes it back if it is the reader's.
    Q_INVOKABLE void toggleReaction(const QString& statusId, const QString& name);
    /// G35 — a new post quoting this one, in the composer.
    Q_INVOKABLE void quoteStatus(const QString& statusId);
    /// G35 — the posts that quote this one, in the saved-feed pane.
    Q_INVOKABLE void openQuotes(const QString& statusId);
    /// G35 — the reader's post, taken out of someone's quote of it.
    /// Asks first (detachConfirmationRequested): it cannot be undone.
    Q_INVOKABLE void requestDetachQuote(const QString& ownStatusId, const QString& quotingId);
    Q_INVOKABLE void detachQuote(const QString& ownStatusId, const QString& quotingId);
    /// Batch 11 — one request to the account's server ("GET",
    /// "api/v1/memories/on_this_day", body or null); hear its finished().
    Q_INVOKABLE QObject* api(const QString& method, const QString& path, const QVariant& body = {});
    /// The same for a route that takes a Nextcloud login and refuses the
    /// Social token (Bluesky, held posts, the calendar): sent with the app
    /// password of the connected Nextcloud. Without one it fails at once and
    /// says to connect; nextcloudLoginAvailable tells beforehand.
    Q_INVOKABLE QObject* nextcloudApi(const QString& method, const QString& path, const QVariant& body = {});
    [[nodiscard]] bool nextcloudLoginAvailable() const { return client_->hasNextcloudLogin(); }
    /// Batch 11 — any list of posts the server serves, in the saved-feed pane.
    Q_INVOKABLE void openFeed(const QString& path, const QString& title);
    /// Writes text to a file the person chose (a CSV, an export).
    Q_INVOKABLE bool saveTextFile(const QUrl& file, const QString& text);
    /// Batch 11 — is this a Nextcloud Social server?
    Q_INVOKABLE [[nodiscard]] bool isNextcloud() const { return capabilities_.isNextcloudSocial(); }
    /// G08 — a launch's arguments (this one's, or a second one's handed
    /// over): compose, open a link or a profile, a hashtag, a mode, Settings.
    void handleLaunch(const QStringList& arguments);
    /// A link from content (a post, a card, a server's page) leaving the
    /// app, under html::linkPermission: a web page opens; another app's link
    /// asks first (externalLinkConfirmationRequested); the app's own scheme,
    /// file:, javascript: and data: never open.
    Q_INVOKABLE void openContentLink(const QString& address) { openExternally(QUrl(address)); }
    /// A server's own page (about, privacy, terms) as the markup every text
    /// here is drawn from: no pictures, no styles, links with their address.
    Q_INVOKABLE [[nodiscard]] QString styledContent(const QString& html) const;
    /// The reader agreed to open a link another app handles.
    Q_INVOKABLE void confirmExternalLink(const QString& address);
    /// G84 — {posts, images} in bytes, and both cleared (accounts, drafts
    /// and settings stay).
    Q_INVOKABLE [[nodiscard]] QVariantMap storageUsage() const;
    /// G110 — what was dropped on the window: text (or a link) for the
    /// body, local files as attachments. Opens the composer.
    Q_INVOKABLE void composeWith(const QString& text, const QList<QUrl>& files);
    /// G39 — a post as a card to render as an image: author, handle, body
    /// (styled), date, server.
    Q_INVOKABLE [[nodiscard]] QVariantMap statusCard(const QString& statusId);
    /// G39 — the open thread's posts by its first author, in order, as one
    /// article: {title, author, handle, minutes, count, paragraphs}.
    Q_INVOKABLE [[nodiscard]] QVariantMap threadArticle();
    /// G99 — the open thread as "Name: text" lines, for a summary.
    Q_INVOKABLE [[nodiscard]] QString threadPlainText();
    /// G100 — every post of the open thread in another language, through
    /// the server's translation; and back. Returns how many were asked.
    Q_INVOKABLE int translateThread();
    Q_INVOKABLE void showThreadOriginals();
    /// The rendered card on the clipboard (a grabToImage result).
    Q_INVOKABLE void copyImage(const QVariant& image);
    /// G41, G39 — asked from a list, a menu or the thread; the window shows
    /// them.
    Q_INVOKABLE void peek(const QString& statusId) { Q_EMIT peekRequested(statusId); }
    Q_INVOKABLE void shareAsImage(const QString& statusId) { Q_EMIT shareImageRequested(statusId); }
    Q_INVOKABLE void readThreadAsArticle() { Q_EMIT readerRequested(); }
    /// G09 — a thread in a window of its own: a model of the window's, kept
    /// in step with every other list while it lives.
    Q_INVOKABLE QObject* newThreadModel();
    Q_INVOKABLE void loadThreadInto(QObject* model, const QString& statusId);
    Q_INVOKABLE void releaseThreadModel(QObject* model);
    Q_INVOKABLE void openInNewWindow(const QString& statusId) { Q_EMIT threadWindowRequested(statusId); }
    /// G44 — the post's event as an .ics file in the temporary folder, for
    /// the calendar app the system opens it with. Empty when it has none.
    Q_INVOKABLE [[nodiscard]] QUrl eventCalendarFile(const QString& statusId);
    Q_INVOKABLE void clearCache();
    /// Opens the composer as a reply, carrying the parent's handle, an
    /// excerpt and its visibility so 07 §3's clamp can apply.
    Q_INVOKABLE void reply(const QString& statusId);
    /// 11 §2 — opens the report sheet for the author of a post.
    Q_INVOKABLE void report(const QString& statusId);
    /// The post's own public page, in the person's browser.
    Q_INVOKABLE void openInBrowser(const QString& statusId);

    // ---- The post menu. G31. ----------------------------------------------
    /// Whether the post is the reader's own: Pin and Delete are offered on
    /// it, Block and Mute its author are not.
    Q_INVOKABLE [[nodiscard]] bool isOwnStatus(const QString& statusId);
    /// The post's words — its content warning, then its body — on the
    /// clipboard.
    Q_INVOKABLE void copyText(const QString& statusId);
    /// The post's address to the clipboard, from any list.
    Q_INVOKABLE void copyLink(const QString& statusId);
    /// G20 — where a video was left; finished ones leave the list.
    Q_INVOKABLE void reportWatched(const QVariantMap& entry);
    Q_INVOKABLE [[nodiscard]] double watchPosition(const QString& statusId) const;
    Q_INVOKABLE void forgetWatched(const QString& statusId);
    [[nodiscard]] QVariantList continueWatching() const;
    /// A link inside a post, straight to the browser ("Links in This Post").
    Q_INVOKABLE void openLinkInBrowser(const QString& url);
    /// Mute or unmute the conversation: no more notifications from it.
    Q_INVOKABLE void toggleMuteConversation(const QString& statusId);
    /// Pin to, or unpin from, the reader's profile. Own posts only.
    Q_INVOKABLE void togglePin(const QString& statusId);
    /// Deleting federates and cannot be taken back, so it asks first: the
    /// shell gets deleteConfirmationRequested and answers with deleteStatus.
    Q_INVOKABLE void requestDelete(const QString& statusId);
    /// Deletes an own post. It leaves every list once the server agrees; a
    /// refusal is said, because a post believed gone while still public is
    /// the worst way this can fail.
    Q_INVOKABLE void deleteStatus(const QString& statusId);
    /// Blocking and muting federate too, and ask first:
    /// moderationConfirmationRequested("block" | "mute", accountId, name).
    Q_INVOKABLE void requestBlockAuthor(const QString& statusId);
    Q_INVOKABLE void requestMuteAuthor(const QString& statusId);
    /// 11 §1 — both take effect at once: the account's posts leave every
    /// list and the cache rather than waiting for a refresh.
    Q_INVOKABLE void blockAccount(const QString& accountId);
    Q_INVOKABLE void muteAccount(const QString& accountId);
    /// G60 — the mute dialog's choices: for how long (0 = until unmuted)
    /// and whether their notifications go too ("Hide them from Activities
    /// too").
    Q_INVOKABLE void muteAccountFor(const QString& accountId, int durationSeconds,
                                    bool notifications);
    /// G60 — from a profile: ask first, as from a post.
    Q_INVOKABLE void requestBlockAccount(const QString& accountId, const QString& name);
    Q_INVOKABLE void requestMuteAccount(const QString& accountId, const QString& name);

    /// 05 §9 — the menu bar's actions that are not the shell's own: the Post
    /// menu acts on the post open in the thread pane. Returns false for an
    /// id this does not handle, which the shell then handles.
    Q_INVOKABLE bool performAction(const QString& actionId);
    /// The post the keys J and K are on in a list: the Post menu acts on it,
    /// and on the open thread's post without one. Empty for none.
    Q_INVOKABLE void selectPost(const QString& statusId);
    /// Whether a menu item can do anything right now.
    Q_INVOKABLE [[nodiscard]] bool actionEnabled(const QString& actionId) const;
    /// 05 §7 — v2 grouped where the capability is present, v1 otherwise.
    Q_INVOKABLE void refreshNotifications();

    /// 05 §5 — a link in a post's body. The parser resolved its target at
    /// parse time; this looks it up by the post, in whichever list shows it.
    Q_INVOKABLE void activateStatusLink(const QString& statusId, const QString& href);
    /// A mention opens the profile, a hashtag the tag's timeline, and a URL
    /// goes through openUrl().
    Q_INVOKABLE void activateLink(const QString& href, const QString& kind);
    /// 09 §6 — a web link opens in the browser; a link shaped like a post or
    /// a profile is looked up through the reader's server and opened here,
    /// falling back to the browser when the server cannot place it.
    Q_INVOKABLE void openUrl(const QString& url);
    /// File → Open Link…: a pasted post or profile address, or a handle.
    /// Answers with addressOpened or addressFailed; never opens a browser.
    Q_INVOKABLE void openAddress(const QString& typed);
    /// Where a link goes when it leaves the app. QDesktopServices by
    /// default; tests replace it.
    void setExternalUrlOpener(std::function<void(const QUrl&)>);
    Q_INVOKABLE void openProfile(const QString& accountId);
    /// G45 — one's own post into the composer, to edit it in place.
    Q_INVOKABLE void editStatus(const QString& statusId);
    /// G45 — asks first (redraftConfirmationRequested), then deletes the
    /// post keeping its media and opens the composer with what it said.
    Q_INVOKABLE void requestRedraft(const QString& statusId);
    Q_INVOKABLE void redraftStatus(const QString& statusId);
    Q_INVOKABLE void openHashtag(const QString& tag);
    [[nodiscard]] QVariantMap currentTag() const { return currentTag_; }
    [[nodiscard]] QStringList followedTags() const { return followedTags_; }
    Q_INVOKABLE void followTag(const QString& name, bool on);
    /// G79, G76 — menus ask; the window opens the sheet.
    Q_INVOKABLE void requestFilterPost(const QString& statusId) { Q_EMIT filterPostRequested(statusId); }
    Q_INVOKABLE void requestListMembership(const QString& accountId, const QString& name)
    {
        Q_EMIT listMembershipRequested(accountId, name);
    }
    Q_INVOKABLE void refreshFollowedTags();
    /// 10 §4 — translate a status in place, with an undo.
    Q_INVOKABLE void translateStatus(const QString& statusId);
    Q_INVOKABLE void undoTranslation(const QString& statusId);
    /// 05 §4 — the poll a status carries. Indices into its option list.
    Q_INVOKABLE void voteInPoll(const QString& pollId, const QList<int>& choices);
    /// G36 — reads an open poll again: its counts move while the post sits
    /// on screen. The answer replaces the poll in every list and the cache.
    Q_INVOKABLE void refreshPoll(const QString& pollId);

    /// G37 — loads the post's versions into editHistory and asks the shell
    /// to show them (editHistoryRequested).
    Q_INVOKABLE void openEditHistory(const QString& statusId);
    /// G38 — loads who liked ("favourites") or boosted ("boosts") the post
    /// into interactions and asks the shell to show them
    /// (interactionsRequested). Switching kind for the same post reuses it.
    Q_INVOKABLE void openInteractions(const QString& statusId, const QString& kind);

    /// Counts are redacted by Nextcloud while hidden. Recover them lazily
    /// for the rows that are actually being displayed, without reloading lists.
    Q_INVOKABLE [[nodiscard]] bool statusCountsReady(const QString& statusId) const;
    Q_INVOKABLE void requestStatusCounts(const QString& statusId);

    /// Loads whatever is cached for this account before any network call, so
    /// a reconnect paints instantly — 01 §6.
    void loadFromCache();

Q_SIGNALS:
    void statusCountsReset();
    void statusCountsRefreshed(const QString& statusId);
    void storeNoticeChanged();
    /// Another account is about to show, or none: windows holding the one
    /// that leaves close.
    void leavingAccount();
    void externalLinkConfirmationRequested(const QString& address);
    void actAsRequested(const QString& statusId);
    void moderationRequested();
    void blueskyRequested();
    void collectionsRequested();
    void collectionPickerRequested(const QString& statusId);
    void threadWindowRequested(const QString& statusId);
    void peekRequested(const QString& statusId);
    void shareImageRequested(const QString& statusId);
    void readerRequested();
    /// G08 — a launch asked for the window, a mode or Settings.
    void raiseRequested();
    void modeRequested(int mode);
    void settingsRequested();
    void watchingChanged();
    void filterPostRequested(const QString& statusId);
    void listMembershipRequested(const QString& accountId, const QString& name);
    void tagsChanged();
    void detachConfirmationRequested(const QString& ownStatusId, const QString& quotingId);
    void redraftConfirmationRequested(const QString& statusId);
    void stateChanged();
    void syncChanged();
    /// 10 §4 — the shell replaces the body in place and shows the
    /// attribution line.
    void statusTranslated(const QString& statusId, const QString& content,
                          const QString& attribution);
    void translationFailed(const QString& statusId, const QString& reason);
    void toast(const QString& message);
    void nextcloudLoginChanged();
    /// The composer has been set up (a reply) and the shell should show it.
    void composeRequested();
    void boostConfirmationRequested(const QString& statusId, const QString& authorName);
    void addressOpened();
    void addressFailed(const QString& message);
    void openingAddressChanged();
    /// Something a menu item's enabled state depends on changed.
    void actionsChanged();
    void editHistoryRequested();
    void interactionsRequested();
    void interactionsChanged();
    void deleteConfirmationRequested(const QString& statusId);
    void moderationConfirmationRequested(const QString& kind, const QString& accountId,
                                         const QString& name);
    void quickReplyChanged();
    void quickReplySent(const QString& statusId);
    void quickReplyFailed(const QString& message);
    void sourceChanged();
    void newPostsChanged();
    /// The held posts were let in: the list scrolls to its top.
    void newPostsShown();
    void timelineStateChanged();
    void notificationsStateChanged();
    /// G65 — a first page of notifications arrived (a poll, a refresh, the
    /// socket), before reading it on screen moves the marker.
    void notificationsFetched(const QList<models::Notification>& page);
    /// The server's notifications marker is now known.
    void notificationsMarkerLoaded();
    void followRequestsChanged();
    /// G04 — another account is showing now: whatever a window remembers
    /// per account (the modes it has loaded) starts over.
    void accountSwitched();
    /// The shell shows the sign-in screen over the window.
    void signInRequested();
    void removeAccountConfirmationRequested(const QString& localId, const QString& handle);

private:
    void setState(State, const QString& text);
    void fetch(bool atHead);

    [[nodiscard]] FeedController* feed(models::FeedMode);
    void configureFeeds();

    void adoptAccount(const store::StoredAccount&, const QString& token,
                      const network::ClientRegistration& registration = {});
    void passNextcloudLogin();
    void restoreLastAccount();
    /// G04 — shows a stored account: its token from the credential store
    /// (or `token` when given), its settings, its cache. Expired when the
    /// token is missing or the row is marked.
    void activate(const store::StoredAccount&, const std::optional<QString>& token = {});
    /// Closes everything the account showing has open, before another is
    /// shown or none is.
    void leaveAccount();
    /// No account left: the sign-in screen.
    void showNoAccount();
    /// Called on every account change: hands the new client to everything
    /// that holds one, so nothing is left pointing at the previous server.
    void rewireForAccount();
    void startSync();
    void stopSync();
    /// 02 §3 — capabilities are refreshed on launch, not only at sign-in.
    /// Today that covers what an administrator is expected to change under
    /// a signed-in account: who may read Local and Global (G12).
    void refreshInstance();

    /// Every list model that can show a post, for actions that must reach
    /// all of them.
    [[nodiscard]] QList<TimelineModel*> timelineModels();
    /// The post as some list shows it, else as the cache holds it.
    [[nodiscard]] std::optional<models::Status> findStatus(const QString& statusId);
    [[nodiscard]] std::optional<bool> currentInteraction(const QString& statusId,
                                                         TimelineModel::Interaction);
    void setInteractionEverywhere(const QString& statusId, TimelineModel::Interaction,
                                  bool on);
    void runInteraction(const QString& statusId, TimelineModel::Interaction);
    void openExternally(const QUrl&);
    /// Fetches the thread's context; `refresh` keeps what is on screen and
    /// replaces it once the answer is in, for a reload after a reply.
    void loadThread(const QString& statusId, bool refresh);
    /// The post as the server has it now, written into every list and the
    /// cache — fresh counts, the posting app, a later edit.
    void amendPost(const QString& statusId, const QJsonObject& social);
    void adoptFreshStatus(const models::Status&);
    void moderateAccount(const QString& accountId, bool block, int durationSeconds = 0,
                         bool notifications = true);
    /// A poll as the server answered it, in every list and the cache.
    void adoptPoll(const models::Poll&);
    /// Whom a reply to `status` names, without anyone `words` names already.
    [[nodiscard]] QStringList replyHandles(const models::Status& status, const QString& words) const;
    /// Sets the composer up as a reply. `draft` replaces its body when set.
    bool prepareReply(const QString& statusId, const QString& draft = {});
    /// 03 §5 — a 401 is confirmed with verify_credentials before the
    /// account is marked: a stray 401 from one route is not an expired
    /// sign-in.
    void handleAuthenticationFailure();
    void expireSession();
    /// 03 §4 — against the account's own server, which need not be the
    /// one showing.
    void revokeToken(const QUrl& apiBase, const QString& accountId, const QString& instanceHost,
                     const QString& token);
    /// The source's cache key, and the state that goes with the source.
    void applySource(const QString& source);
    /// Head posts just merged: held behind the pill when the reader is not
    /// at the top, shown at once otherwise.
    void adoptNewPosts(const QStringList& insertedIds, bool wasEmpty);
    void setOffline(bool);
    /// G15 — reads the markers, the cache's first, then the server's.
    void loadMarkers();
    void adoptHomeMarker(const QString& id);
    void sendHomeMarker();
    /// G68 — decodes a v1 array or a v2 grouped page.
    [[nodiscard]] static QList<models::Notification> decodeNotifications(
        const network::Response&);
    void refreshUnreadCount();
    /// Starts a visit's per-account timeline state from nothing.
    void resetTimelineState();

    TimelineModel* model_ = nullptr;
    TimelineModel catchUp_;
    ThreadModel* thread_ = nullptr;
    QList<QPointer<ThreadModel>> windowThreads_;
    ComposerController* composer_ = nullptr;
    NotificationModel* notifications_ = nullptr;
    QHash<models::FeedMode, FeedController*> feeds_;
    std::unique_ptr<store::Database> db_;
    std::unique_ptr<store::TimelineRepository> repo_;
    std::unique_ptr<store::DraftRepository> drafts_;
    std::unique_ptr<store::AccountRepository> accounts_;
    SignInController* signInFlow_ = nullptr;
    ServerFinder* serverFinder_ = nullptr;
    PostingAccounts* posting_ = nullptr;
    /// Tells whatever posts who the shown account is, whenever that, its
    /// sign-in or its choices change.
    void passPostingAccount();
    network::ApiClient* postingClient_ = nullptr;
    network::MediaUploader* postingUploader_ = nullptr;
    network::StreamingClient* streaming_ = nullptr;
    intelligence::ServerTranslationService* translation_ = nullptr;
    design::DesignTokens* tokens_ = nullptr;
    SettingsController* settings_ = nullptr;
    qint64 rolePermissions_ = 0;
    void refreshRole();
    [[nodiscard]] QString countsPendingKey() const;
    void pullCountsPreference();
    void editCountsPreference(bool show);
    void writeCountsPreference();
    void resetStatusCounts(bool recover);
    void pumpStatusCounts();
    bool countsConfirmed_ = false;
    bool countsPreferenceReady_ = false;
    bool countsLocalOnly_ = false;
    bool countsWriting_ = false;
    bool countsRecovery_ = false;
    std::optional<bool> countsDesired_;
    quint64 countsEdit_ = 0;
    quint64 countsRecoveryGeneration_ = 0;
    QSet<QString> countsReadyIds_;
    QSet<QString> countsRequestedIds_;
    QStringList countsQueue_;
    int countsRequests_ = 0;
    BreakReminderClock* breakReminder_ = nullptr;
    BreakReminderPreference* breakReminderPreference_ = nullptr;
    ProfileController profile_;
    ProfileEditor profileEditor_;
    AccountsModel accountsModel_;
    SafetyPledge pledge_;
    QString timelineError_;
    bool signingInShown_ = false;
    SearchController search_;
    ModerationController moderation_;
    FiltersController filters_;
    NotificationPolicyController notificationPolicy_;
    QVariantMap currentTag_;
    QStringList followedTags_;
    EndpointFeed saved_;
    EndpointFeed pinned_;
    ConversationsModel conversations_;
    ChatController chat_;
    MediaSession media_;
    StoriesController stories_;
    GettingStartedController gettingStarted_;
    NextcloudConnection* nextcloud_ = nullptr;
    AccountBackup backup_;
    ServerPages pages_;
    ListsModel lists_;
    EditHistoryModel editHistory_;
    AccountListModel interactions_;
    QString interactionsKind_;
    QString interactionsStatusId_;
    SyncScheduler scheduler_;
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
    bool expired_ = false;
    std::optional<models::Status> selected_;   ///< see selectPost()
    /// The credential store could not be read, so the sign-in may be fine.
    bool tokenUnreadable_ = false;
    bool openingAddress_ = false;
    bool quickReplySending_ = false;
    /// The words and key of the last quick reply sent: a retry of the same
    /// words reuses the key, so a send whose answer was lost posts once.
    QString quickReplyAttempt_;
    QString quickReplyKey_;
    /// Quoted posts asked for, so a row scrolling back does not ask twice.
    QSet<QString> quotesRequested_;
    /// Bumped by every link lookup, so a slow answer for an earlier click
    /// is dropped rather than opening something nobody is waiting for.
    int linkLookup_ = 0;
    /// The thread asked for last; an answer for any other — or after the
    /// thread was closed — is dropped rather than reopening it.
    QString openThreadId_;
    std::function<void(const QUrl&)> openExternal_;

    // ---- Batch 3. ---------------------------------------------------------
    AnnouncementsModel announcements_;
    QString source_ = QStringLiteral("federated");
    /// How many cached rows My Feed shows; grows as older pages and new
    /// posts arrive, so neither pushes the other out of the list.
    int shownLimit_ = 200;
    /// Bumped when the source or account changes, so a page for the
    /// previous one is dropped.
    int fetchGeneration_ = 0;
    QStringList held_;
    bool readingAtTop_ = true;
    QString fillingGap_;
    bool offline_ = false;
    /// G15 — the home marker as last known (sent or read), one waiting to
    /// be sent, and whether the server has markers at all (a 404 says not).
    QString homeMarker_;
    QString pendingHomeMarker_;
    bool markersAvailable_ = true;
    /// The server's markers have been read (or found missing): until then
    /// nothing moves the notifications marker, which would overwrite one
    /// set on another device before it was seen.
    bool markersLoaded_ = false;
    /// The caught-up line is placed once per visit, before the reader
    /// moves the marker.
    bool caughtUpSettled_ = false;
    QString caughtUpId_;
    bool notificationsVisible_ = false;
    /// Moves the server's notifications marker to the newest row held,
    /// leaving the rows' "new" marks alone.
    /// `asked`: the reader pressed "Mark all as read", which goes ahead
    /// even before the server's markers are in.
    void advanceNotificationsMarker(bool asked = false);
    QTimer markerTimer_;
    QDateTime lastMarkerSent_;
    QString notificationsMarker_;
    bool unreadCountAvailable_ = true;
    bool notificationsLoading_ = false;
    bool notificationsExhausted_ = false;
    QString notificationsError_;
    void setNotificationsError(const QString& error);
    /// The filter the notification list was last loaded with; a page for
    /// another one replaces the list rather than merging into it.
    QString notificationsFilterLoaded_;
    int notificationsGeneration_ = 0;
    // ---- Batch 4. ---------------------------------------------------------
    AccountListModel followRequests_;
    /// The newest follow_request notification seen; a newer one means a new
    /// request, and the list is read again.
    QString newestRequestNote_;
    void answerFollowRequest(const QString& accountId, bool accept);
    bool storeAvailable_ = false;

    // ---- Keeping up to date. SessionSync.cpp ------------------------------
    /// Wraps the handler of a reply so that it only runs while the account
    /// that asked is still the one showing: after a switch, or after signing
    /// in again, a late answer belongs to nobody.
    template <typename Handler>
    [[nodiscard]] auto forThisAccount(Handler handler)
    {
        return [this, visit = accountVisit_, handler = std::move(handler)]<typename T>(
                   const network::Result<T>& reply) mutable {
            if (visit == accountVisit_) {
                handler(reply);
            }
        };
    }
    /// Counts up whenever an account is shown or left.
    int accountVisit_ = 0;

    void openStore();
    void tellStoreProblem(store::StoreProblem);
    void connectSync();
    /// The connection was lost, or the computer slept: what was under way
    /// is given up and everything on screen is asked for again.
    void resumeSync();
    void adoptStreamedStatus(const QByteArray& payload);
    /// The server said the post is gone: out of every list and the cache.
    void removeEverywhere(const QString& statusId);
    /// Shows the cached list again. With `changed`, only those posts (and
    /// those boosting or quoting them) are read; the other rows stay.
    void loadFromCache(const std::optional<QSet<QString>>& changed);
    [[nodiscard]] bool rankedSource() const { return source_ == QLatin1String("interests"); }
    void readNotificationPages(bool grouped, const QString& filter, int generation,
                               QList<models::Notification> collected, int pages);
    void adoptNotifications(const QList<models::Notification>& page, bool more, bool meets,
                            const QString& filter);

    QString storeNotice_;
    std::unique_ptr<QThread> maintenance_;
    std::atomic_bool maintenanceCancelled_ = false;
    /// Nothing can be missing between the newest post cached for Home and
    /// the next one the stream brings.
    bool homeContinuous_ = false;
    bool wasStreaming_ = false;
    /// Counts the stream's connections, so a page knows whether the one it
    /// was asked for under still stands.
    int streamEpoch_ = 0;
    /// Another look at the top is wanted once the page under way is in.
    bool headQueued_ = false;
    bool timelineExhausted_ = false;
    /// "For you" is paged by the server's cursor: its ids have no order.
    QUrl olderCursor_;
    /// The last older page failed then; the list asks again on every pixel
    /// scrolled, the server is asked again after a while.
    QElapsedTimer olderFailed_;
    QTimer notificationsSoon_;
    int notificationsListGeneration_ = 0;
    /// Calendar files handed to another program; gone with the app.
    std::unique_ptr<QTemporaryDir> eventFiles_;
};

}  // namespace aloha::ui
