// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 12 §2 — a QNetworkAccessManager subclass overriding createRequest, the
// direct analogue of the Apple app's URLProtocol subclass. Every
// configuration must produce a working app in the integration tests, and the
// no-rewrite one is still the most important test in the suite.

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QUrl>

#include <optional>
#include <utility>

namespace aloha::network::testing {

class MockServer : public QNetworkAccessManager {
    Q_OBJECT

public:
    enum class Flavour {
        /// Nextcloud Social with the PR #2250 rewrite rules: API at the root.
        NextcloudRewritten,
        /// Nextcloud Social without them: API only under
        /// /index.php/apps/social/. The most important configuration.
        NextcloudNoRewrite,
        Mastodon43,
        /// Serves the Mastodon surface and 404s every extension route.
        NoExtensions,
        RateLimited,
        MalformedEntities,
        /// Advertises a streaming URL and serves /health.
        StreamingWorking,
        /// Advertises a streaming URL whose proxy refuses the upgrade — the
        /// common self-hosted misconfiguration 02 §3's health probe exists
        /// for.
        StreamingBroken,
    };

    explicit MockServer(Flavour, QObject* parent = nullptr);

    [[nodiscard]] Flavour flavour() const { return flavour_; }
    [[nodiscard]] QString host() const { return host_; }
    /// The base a correct probe should settle on for this flavour.
    [[nodiscard]] QUrl expectedApiBase() const;

    /// Every absolute URL the mock was asked for, in order. Lets a test
    /// assert that no request reached an origin host — 06 §3.
    [[nodiscard]] QStringList requestLog() const { return requestLog_; }
    void clearLog() { requestLog_.clear(); requests_.clear(); }

    /// One request as the server saw it: what a test asserts on when the
    /// route alone is not the whole story — a form body, a bearer token.
    struct LoggedRequest {
        QByteArray method;
        QUrl url;
        QByteArray body;
        QByteArray authorization;
        QByteArray idempotencyKey;
        QByteArray ifMatch;
        QByteArray ifNoneMatch;
    };
    [[nodiscard]] QList<LoggedRequest> requests() const { return requests_; }
    /// The requests whose method matches and whose path ends with `suffix`.
    [[nodiscard]] QList<LoggedRequest> requestsTo(const QByteArray& method,
                                                  const QString& suffix) const;

    /// The files in the account's Nextcloud, by path ("Aloha Social/…").
    [[nodiscard]] QMap<QString, QByteArray>& files() { return files_; }
    [[nodiscard]] QSet<QString>& folders() { return folders_; }

    /// Every request that carries a bearer token is refused with 401, as a
    /// server does once a token has been revoked or has expired — 03 §5.
    void setRejectTokens(bool reject) { rejectTokens_ = reject; }
    /// Status actions (favourite, boost, bookmark, pin, mute and their undos,
    /// delete, block, mute an account) and the edit history answer 500, so a
    /// test can see an optimistic change being put back or a failure said.
    void setFailStatusActions(bool fail) { failStatusActions_ = fail; }
    /// POST /api/v1/statuses answers 422, as a server refusing a post does.
    void setFailPosting(bool fail) { failPosting_ = fail; }

    // ---- Posting. --------------------------------------------------------
    /// The next `times` requests with this method whose path ends with
    /// `suffix` get this answer instead of the usual one. Status 0 is a
    /// connection that fails.
    void answerNext(const QByteArray& method, const QString& suffix, int status,
                    const QByteArray& body = "{}", int times = 1)
    {
        prepared_.append({method, suffix, status, body, times});
    }
    /// The posts sent, in order: the bodies of POST /api/v1/statuses.
    [[nodiscard]] QList<QJsonObject> sentPosts() const;

    /// Number of statuses a timeline page returns. Used to exercise the
    /// short-page and gap rules.
    void setPageSize(int n) { pageSize_ = n; }

    // ---- Batch 3: a timeline that pages like a real one. -----------------
    /// The timeline every /api/v1/timelines/{home,public} request reads,
    /// as post numbers, any order (served newest — highest — first). Once
    /// set, max_id, since_id and min_id are honoured as Mastodon honours
    /// them, so the head, the gap and the older pages are each a different
    /// slice. Unset (the default), every page is posts 1…n as before.
    void setTimeline(const QList<int>& posts);
    /// New posts arriving on the server.
    void addToTimeline(const QList<int>& posts);
    /// What a post in that timeline is: "boost" (a boost by bob of post
    /// n + 100000), "photo", "video" (long, landscape), "short" or "audio"
    /// (with that attachment), "reply" (to someone else), "selfreply" (to its author's
    /// own post) or "replytome" (to the reader, account 1's post… the reader
    /// is account 1, so a reply to them is in_reply_to_account_id 1 from
    /// another author).
    void setTimelineKind(int post, const QString& kind) { timelineKinds_.insert(post, kind); }
    /// The direct-message threads, by number, the latest first; the ones in
    /// `unread` are.
    void setConversations(const QList<int>& latestFirst, const QList<int>& unread = {})
    {
        conversations_ = latestFirst;
        unreadConversations_ = unread;
    }
    /// A post the server no longer has: gone from its timeline.
    void removeFromTimeline(int post) { timeline_.removeAll(post); }
    /// Requests whose path contains `part` get no answer at all until it is
    /// set empty again, as on a connection that died; the ones already
    /// waiting then are answered.
    void setSilent(const QString& part);
    /// Answers new requests again, and never those already waiting.
    void forgetSilent() { silent_.clear(); waiting_.clear(); }
    /// Every request fails without a reply, as it does with no network.
    void setOffline(bool offline) { offline_ = offline; }
    /// G69 — this many filtered notification requests, from strangers.
    void setFilteredRequests(int count);
    /// G70 — single posts and their threads come back as direct messages.
    void setDirectMessages(bool on) { directMessages_ = on; }
    /// G19 — the carousel holds stories from this many people.
    void setStoryPeople(int count) { storyPeople_ = count; }
    /// The number the carousel gives the s-th story of the p-th person; the
    /// first person is the reader.
    [[nodiscard]] static QString storyId(int p, int s) { return QString::number(p * 10 + s); }
    /// What was said to a story so far, as /stories/reactions lists it.
    [[nodiscard]] QJsonArray storyAnswers(const QString& id) const { return storyAnswers_.value(id); }
    /// Mastodon 4.4's configuration.timelines_access.live_feeds.
    void setLiveFeedsAccess(const QString& local, const QString& remote)
    {
        liveFeedsLocal_ = local;
        liveFeedsRemote_ = remote;
    }

    /// G15 — GET /api/v1/markers answers 404, as a server without them.
    void setMarkersMissing(bool missing) { markersMissing_ = missing; }
    /// A marker as the server holds it (another device set it).
    void setMarker(const QString& timeline, const QString& lastReadId)
    {
        markers_.insert(timeline, lastReadId);
    }
    [[nodiscard]] QString marker(const QString& timeline) const
    {
        return markers_.value(timeline);
    }

    /// G68 — how many notifications the server holds, newest numbered
    /// highest. 0 (the default) serves an empty list. Paged by max_id /
    /// min_id / since_id, v1 and v2 alike.
    void setNotificationCount(int n) { notificationCount_ = n; }
    /// .../notifications/unread_count answers 404.
    void setUnreadCountMissing(bool missing) { unreadCountMissing_ = missing; }

    // ---- Batch 4: notifications and presence. ----------------------------
    /// What notification n is: "mention" (even n) and "favourite" (odd n)
    /// unless told otherwise — "follow", "follow_request", "reblog",
    /// "status", "tagged", … A follow or a request carries no post.
    void setNotificationKind(int n, const QString& kind) { notificationKinds_.insert(n, kind); }
    /// created_at for every notification; the moment of the request when
    /// unset.
    void setNotificationTime(const QDateTime& when) { notificationTime_ = when; }
    /// v2: notification n is a group of `size` (group_key "group-n", sampled
    /// bob and carol). GET /api/v2/notifications/group-n/accounts lists
    /// bob, carol and dan.
    void setNotificationGroupSize(int n, int size) { groupSizes_.insert(n, size); }
    /// G64 — `n` people waiting (ids 60…), served by
    /// GET /api/v1/follow_requests and answered by POST …/authorize|reject,
    /// which takes them off the list.
    void setFollowRequests(int n);
    [[nodiscard]] QStringList followRequestIds() const { return followRequests_; }
    /// The answers to a follow request fail with 500.
    void setFailFollowRequests(bool fail) { failFollowRequests_ = fail; }

    /// G17 — serve two announcements, the first unread, the second read
    /// with a reaction. Off by default: an empty list.
    void setServeAnnouncements(bool serve) { serveAnnouncements_ = serve; }
    /// GET /api/v1/announcements answers 404.
    void setAnnouncementsMissing(bool missing) { announcementsMissing_ = missing; }

    // -- Wellbeing: the per-user break reminder. 02 §8. ----------------------
    /// The signed-in user's stored value on the Nextcloud flavours, which
    /// serve it in /api/v1/preferences and on /api/v1/social/break_reminder.
    /// The other flavours serve neither, as Mastodon does. Default 30.
    void setBreakReminderMinutes(int minutes) { breakReminderMinutes_ = minutes; }
    [[nodiscard]] int breakReminderMinutes() const { return breakReminderMinutes_; }
    /// Every write to the route answers 500, so a client's revert path runs.
    void setRefuseBreakReminderWrites(bool refuse) { refuseBreakReminderWrites_ = refuse; }
    /// The verb and body of the most recent request (from requests()), for
    /// asserting what a write actually sent.
    [[nodiscard]] QByteArray lastRequestMethod() const
    {
        return requests_.isEmpty() ? QByteArray{} : requests_.last().method;
    }
    [[nodiscard]] QByteArray lastRequestBody() const
    {
        return requests_.isEmpty() ? QByteArray{} : requests_.last().body;
    }

    // ---- Batch 5: accounts and profiles. ---------------------------------
    /// A second (third…) person on this server: requests carrying `token`
    /// are theirs, and verify_credentials answers with them. Any other
    /// token is alice, account 1.
    void setAccountForToken(const QString& token, const QString& id, const QString& username)
    {
        tokenAccounts_.insert(token.toUtf8(), {id, username});
    }
    /// The reader's own profile as the server holds it now — what
    /// verify_credentials answers, with `source`, and what update_credentials
    /// changes.
    [[nodiscard]] QJsonObject profile() const;
    /// A server whose identity backend owns the name and the picture
    /// (LDAP, SAML): update_credentials answers 422 when either is sent.
    void setManagedIdentity(bool managed) { managedIdentity_ = managed; }
    /// The parts of the last update_credentials, by name. A file part's
    /// filename and type are under "<name>@filename" and "<name>@type".
    [[nodiscard]] QHash<QString, QByteArray> lastProfileUpdate() const
    {
        return lastProfileUpdate_;
    }
    /// The relationship to account `id` as the server holds it; follow,
    /// unfollow, note, pin, remove_from_followers, block and mute change it.
    [[nodiscard]] QJsonObject relationship(const QString& id) const;
    void setRelationship(const QString& id, const QJsonObject& fields);
    /// Account `id` is locked: a follow is a request.
    void setLockedAccount(const QString& id) { lockedAccounts_.insert(id); }
    /// The hashtags every account features.
    void setFeaturedTags(const QStringList& tags) { featuredTags_ = tags; }
    /// How many people the reader follows who follow the account asked
    /// about (bob, carol, dan, erin, …).
    void setFamiliarFollowers(int n) { familiarFollowers_ = n; }
    /// Account `id` has moved to account 77, "newhome".
    void setMovedAccount(const QString& id) { movedAccount_ = id; }

    /// One route's answer, given by the test, before the built-in ones. `access`
    /// Token refuses a request without a bearer token (401), as the server's
    /// routes for signed-in people do.
    enum class Access { Public, Token };
    void setAnswer(const QByteArray& method, const QString& path, const QJsonValue& body,
                   Access access = Access::Token, int status = 200);
    /// A field of the reader's own account (following_count, …).
    void setProfileField(const QString& name, const QJsonValue& value);

    // ---- Nextcloud Social's own routes (MockSocial.cpp). -----------------
    /// Answered as the server's controllers answer them, refusals included.
    /// alice's Nextcloud password is "nextcloud-password"; any other but
    /// "wrong" is taken for an app password.
    void setSocial(const QString& key, const QJsonValue& value);
    [[nodiscard]] QJsonValue social(const QString& key);
    /// What the export route sends: not text, and not JSON.
    [[nodiscard]] static QByteArray archiveBytes();

protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest&,
                                 QIODevice* outgoing) override;

private:
    struct GivenAnswer {
        int status = 200;
        QByteArray body;
        Access access = Access::Token;
    };
    QHash<QByteArray, GivenAnswer> given_;   // "GET /api/v1/…"
    struct Route {
        int status = 200;
        QByteArray body;
        QByteArray link;
        QByteArray contentType = "application/json";
        QByteArray etag;

        // Constructors rather than aggregate initialisation: almost every
        // route names two of the four fields, and -Wmissing-field-initializers
        // is an error in CI.
        Route() = default;
        Route(int httpStatus, QByteArray payload)
            : status(httpStatus), body(std::move(payload)) {}
        Route(int httpStatus, QByteArray payload, QByteArray linkHeader)
            : status(httpStatus), body(std::move(payload)),
              link(std::move(linkHeader)) {}
        Route(int httpStatus, QByteArray payload, QByteArray linkHeader,
              QByteArray type)
            : status(httpStatus), body(std::move(payload)),
              link(std::move(linkHeader)), contentType(std::move(type)) {}
    };

    struct Prepared {
        QByteArray method;
        QString suffix;
        int status = 200;
        QByteArray body;
        int times = 1;
    };
    QList<Prepared> prepared_;
    [[nodiscard]] std::optional<Route> preparedRoute(const QByteArray& method, const QString& path);
    /// Uploads: POST /api/v2/media, GET and PUT /api/v1/media/{id}, and the
    /// Nextcloud file route, which takes the Nextcloud login only.
    [[nodiscard]] std::optional<Route> mediaRoute(const QString& path, const LoggedRequest&) const;
    mutable int uploaded_ = 0;

    [[nodiscard]] Route resolve(const QString& path, const QUrlQuery&,
                                Operation, const QByteArray& body = {}) const;
    [[nodiscard]] bool pathIsUnderApiBase(QString& path) const;
    /// `idOffset` keeps the lists apart: Home's posts are 1…n, a bookmark
    /// page's 201…, a video page's 501…, so a test can tell which list an
    /// action came from by the id it reached.
    [[nodiscard]] QByteArray timelinePage(const QUrlQuery&, int idOffset = 0) const;
    [[nodiscard]] Route searchResults(const QUrlQuery&) const;
    [[nodiscard]] Route statusRoute(const QString& path, Operation, const QByteArray& body) const;
    [[nodiscard]] Route createStatus(const QByteArray& body) const;
    /// Each created post gets its own id (9999, 10000, …), so a thread chains.
    mutable int created_ = 0;
    /// Batch 7 — filters, followed tags, lists, the notification policy and
    /// filtered requests, kept as a server would between requests.
    [[nodiscard]] std::optional<Route> safetyRoute(const QString& path, const QUrlQuery& query,
                                                   Operation op, const QByteArray& body) const;
    mutable QJsonArray filters_;
    mutable int nextFilter_ = 1;
    mutable QStringList followedTags_{QStringLiteral("photography")};
    mutable QJsonObject policy_;
    mutable QJsonArray filteredRequests_;
    bool directMessages_ = false;
    QList<int> conversations_;
    QList<int> unreadConversations_;
    int storyPeople_ = 0;
    mutable QJsonArray lists_;
    mutable QMap<QString, QStringList> listMembers_;
    [[nodiscard]] Route worldPage(const QString& path, const QUrlQuery&) const;
    [[nodiscard]] int postNumber(const QString& id) const;
    [[nodiscard]] Route notificationsPage(bool grouped, const QUrlQuery&) const;
    [[nodiscard]] Route markersRoute(Operation, const QByteArray& body) const;
    [[nodiscard]] Route announcementsRoute(const QString& path, Operation) const;
    [[nodiscard]] Route followRequestsRoute(const QString& path, Operation) const;
    /// Pixelfed's v1.2 story routes, as PixelfedController has them.
    [[nodiscard]] std::optional<Route> storiesRoute(QString path, const QUrlQuery& query,
                                                    const QByteArray& method, const QByteArray& body,
                                                    const QByteArray& authorization);
    /// The break-reminder route and the preferences document. Not const:
    /// a PATCH changes what the next read answers.
    [[nodiscard]] std::optional<Route> wellbeingRoute(QString path, const QByteArray& method,
                                                      const QByteArray& body);

    /// Accounts, relationships and the profile. Not const: writes change
    /// what the next read answers.
    [[nodiscard]] std::optional<Route> accountsRoute(QString path, const QUrlQuery&,
                                                     const QByteArray& method,
                                                     const QByteArray& body);
    [[nodiscard]] QJsonObject& relationshipEntry(const QString& id);
    [[nodiscard]] std::optional<Route> socialRoute(const QString& path, const QUrlQuery&,
                                                   const LoggedRequest&);
    [[nodiscard]] QJsonObject& socialState();
    [[nodiscard]] std::optional<Route> davRoute(const QUrl&, const LoggedRequest&);

    Flavour flavour_;
    QString host_ = QStringLiteral("cloud.example");
    QStringList requestLog_;
    QMap<QString, QByteArray> files_;
    QSet<QString> folders_;
    QList<LoggedRequest> requests_;
    bool rejectTokens_ = false;
    bool failStatusActions_ = false;
    bool failPosting_ = false;
    int pageSize_ = 20;
    int breakReminderMinutes_ = 30;
    bool refuseBreakReminderWrites_ = false;
    mutable int requestCount_ = 0;
    QList<int> timeline_;
    QHash<int, QString> timelineKinds_;
    bool offline_ = false;
    QString silent_;
    QList<QPointer<QNetworkReply>> waiting_;
    QString liveFeedsLocal_;
    QString liveFeedsRemote_;
    bool markersMissing_ = false;
    mutable QHash<QString, QString> markers_;
    int notificationCount_ = 0;
    bool unreadCountMissing_ = false;
    bool serveAnnouncements_ = false;
    bool announcementsMissing_ = false;
    mutable QSet<QString> dismissedAnnouncements_;
    QHash<int, QString> notificationKinds_;
    QDateTime notificationTime_;
    QHash<int, int> groupSizes_;
    mutable QStringList followRequests_;
    bool failFollowRequests_ = false;
    QHash<QByteArray, std::pair<QString, QString>> tokenAccounts_;
    QHash<QString, QJsonArray> storyAnswers_;
    /// Who the request being answered is from: id and username.
    std::pair<QString, QString> caller_{QStringLiteral("1"), QStringLiteral("alice")};
    mutable QJsonObject profile_;
    bool managedIdentity_ = false;
    QHash<QString, QByteArray> lastProfileUpdate_;
    QHash<QString, QJsonObject> relationships_;
    QSet<QString> lockedAccounts_;
    QStringList featuredTags_;
    int familiarFollowers_ = 0;
    QString movedAccount_;
    QJsonObject social_;
};

}  // namespace aloha::network::testing
