// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 01 §3 / 02 §6 — endpoints are declared once, as factory functions grouped by
// area. No string concatenation at call sites, ever: a route reachable only by
// pasting a path together is a defect, and a route change should be one edit.

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QJsonObject>
#include <QStringList>
#include <QString>
#include <QUrl>
#include <QUrlQuery>

#include <optional>

namespace aloha::network {

/// 06 §2 — the media narrowings are Nextcloud Social's own and are only ever
/// sent where the capability probe found them.
struct TimelineNarrowing {
    bool onlyMedia = false;
    bool onlyVideo = false;
    bool onlyNews  = false;
    bool onlyShort = false;
};

/// G61 — what a profile's list of posts asks for. `exclude_replies`,
/// `exclude_reblogs`, `only_media`, `pinned` and `tagged` are Mastodon's own;
/// `media_type` ("image" or "video") is Aloha Social's, and a server that
/// does not know it reads `only_media` alone.
struct ProfilePostFilter {
    bool excludeReplies = true;
    bool excludeReblogs = false;
    bool onlyMedia = false;
    QString mediaType;
    /// A hashtag, without '#'.
    QString tagged;
    bool pinned = false;
};

/// G58 — a picture for the profile, already stripped of its metadata.
struct ProfileImage {
    QByteArray data;
    QString filename;
    QString mimeType;
};

/// G58 — only what changed. Sent as multipart/form-data, one encoding for
/// every save, because the pictures need it.
struct ProfileUpdate {
    struct Field {
        QString name;
        QString value;
    };
    std::optional<QString> displayName;
    std::optional<QString> note;
    std::optional<ProfileImage> avatar;
    std::optional<ProfileImage> header;
    std::optional<QList<Field>> fields;
    /// How many fields the profile had before: rows past the new list are
    /// sent empty, which is how Mastodon is told to drop them.
    int previousFieldCount = 0;
    std::optional<bool> locked;
    std::optional<bool> discoverable;
    std::optional<bool> indexable;
    std::optional<bool> bot;
    /// "public", "unlisted", "private" or "direct".
    std::optional<QString> privacy;
    std::optional<bool> sensitive;

    [[nodiscard]] bool isEmpty() const;
    /// Everything but the name and the pictures — what is left to send when
    /// the server says those belong to its identity backend.
    [[nodiscard]] ProfileUpdate withoutIdentity() const;
};

struct Endpoint {
    enum class Method { Get, Post, Put, Patch, Delete };

    Method     method = Method::Get;
    QString    path;              // relative to the account's API base
    QUrlQuery  query;
    QByteArray body;
    QByteArray contentType;
    /// The OAuth scope this route needs. The app requests the coarse grants
    /// (read write follow push), so this is documentation and a test hook
    /// rather than something sent on the wire — 03 §4.
    QString    scope;
    /// Who the request comes from. A few Nextcloud Social routes (Bluesky,
    /// held posts, the calendar) take a Nextcloud sign-in and refuse the
    /// Social token; they are sent with the app password of "Connect your
    /// Nextcloud" — ApiClient::setNextcloudLogin.
    enum class Auth { Token, NextcloudLogin };
    Auth       auth = Auth::Token;
    /// The person's own Nextcloud password, for the few routes that ask for it
    /// to be confirmed (moving away, a Bluesky handle of one's own): sent once
    /// in place of the app password, and kept nowhere.
    QString    password;
    /// How a list goes on. Most routes name the next page in their Link
    /// header; a few of Nextcloud Social's carry none and are asked with the
    /// last id, or with how many there are already.
    enum class Paging { Link, MaxId, Offset };
    Paging     paging = Paging::Link;
    /// Longer than the default for a route that works a while before it
    /// answers (an export). 0 — the default.
    int        timeoutMs = 0;

    [[nodiscard]] QUrl resolve(const QUrl& apiBase) const;
    [[nodiscard]] QByteArray methodName() const;

    Endpoint& withQuery(const QString& key, const QString& value);
    Endpoint& withQueryIf(bool condition, const QString& key, const QString& value);
    Endpoint& withJsonBody(const QJsonObject&);
    Endpoint& withFormBody(const QUrlQuery&);

    // -- Pagination, applied uniformly. 02 §4. -------------------------------
    Endpoint& paged(int limit, const QString& maxId = {}, const QString& minId = {},
                    const QString& sinceId = {});

    // -- Timelines ----------------------------------------------------------
    struct timelines {
        using Narrowing = TimelineNarrowing;
        static Endpoint home(Narrowing = {});
        /// G13 — Nextcloud Social's "For you".
        static Endpoint interests(Narrowing = {});
        static Endpoint pub(bool local, Narrowing = {});
        static Endpoint tag(const QString& name, Narrowing = {});
        static Endpoint list(const QString& listId, Narrowing = {});
        /// 05 §10 — saved things are timelines, not a separate concept, so
        /// they page and cache exactly as the others do.
        static Endpoint bookmarks();
        static Endpoint favourites();
        /// 05 §12 — the direct-message inbox. Each entry is a conversation
        /// with a last status, not a status in its own right.
        static Endpoint conversations();
        static Endpoint markConversationRead(const QString& id);
        static Endpoint removeConversation(const QString& id);
        /// G70
        static Endpoint markAllConversationsRead();
    };

    // -- Statuses -----------------------------------------------------------
    struct statuses {
        static Endpoint fetch(const QString& id);
        /// `withHidden`: with the replies the author of the conversation put
        /// away, each marked so (Nextcloud Social only).
        static Endpoint context(const QString& id, bool withHidden = false);
        static Endpoint source(const QString& id);
        static Endpoint history(const QString& id);
        static Endpoint create(const QJsonObject& payload, const QString& idempotencyKey);
        static Endpoint edit(const QString& id, const QJsonObject& payload);
        static Endpoint remove(const QString& id);
        /// G45 — delete, keeping the media for the redraft.
        static Endpoint redraft(const QString& id);
        static Endpoint favourite(const QString& id, bool on);
        static Endpoint reblog(const QString& id, bool on);
        static Endpoint bookmark(const QString& id, bool on);
        static Endpoint pin(const QString& id, bool on);
        static Endpoint muteConversation(const QString& id, bool on);
        static Endpoint translate(const QString& id, const QString& targetLanguage);
        static Endpoint favouritedBy(const QString& id);
        static Endpoint rebloggedBy(const QString& id);
        /// 05 §5 — the link preview is a separate route on Nextcloud Social
        /// because the timeline payload omits it for unfurled-later links.
        static Endpoint card(const QString& id);
        /// 06 §7 — who a post actually reached. Nextcloud Social only.
        static Endpoint delivery(const QString& id);
    };

    // -- Polls ---------------------------------------------------------------
    struct polls {
        static Endpoint fetch(const QString& id);
        /// 05 §4 — choices are indices into the option list. A single-choice
        /// poll still sends a list, because the server takes one shape.
        static Endpoint vote(const QString& id, const QList<int>& choices);
    };

    // -- Emoji reactions, quotes, interaction policy -------------------------
    // All three are Nextcloud Social's own and all three are capability-gated.
    struct reactions {
        static Endpoint list(const QString& statusId);
        static Endpoint react(const QString& statusId, const QString& name);
        static Endpoint unreact(const QString& statusId, const QString& name);
    };

    struct quotes {
        static Endpoint of(const QString& statusId);
        static Endpoint revoke(const QString& statusId, const QString& quotingId);
        static Endpoint interactionPolicy(const QString& statusId);
        static Endpoint setInteractionPolicy(const QString& statusId,
                                             const QJsonObject& policy);
    };

    // -- Nextcloud Social extensions on a status ----------------------------
    struct statusExtras {
        static Endpoint reportWatched(const QString& id, double position, double duration);
        static Endpoint clearWatched(const QString& id);
        static Endpoint continueWatching();
        /// 02 §6 / 06 §3 — exists and is never called. The server publishes
        /// dislikes_count and wires DislikeService to no controller, so this
        /// waits for the day the route appears.
        static Endpoint dislike(const QString& id);
    };

    // -- Accounts and relationships -----------------------------------------
    struct accounts {
        static Endpoint verifyCredentials();
        static Endpoint fetch(const QString& id);
        static Endpoint statuses(const QString& id, bool onlyMedia, bool excludeReplies);
        /// G61 — a profile tab's posts.
        static Endpoint statuses(const QString& id, const ProfilePostFilter&);
        /// G61 — posts an account is tagged in. Nextcloud Social (Pixelfed's
        /// route).
        static Endpoint tagged(const QString& id);
        /// G59 — the people the reader follows who also follow each account.
        static Endpoint familiarFollowers(const QStringList& ids);
        /// G59 — the accounts the reader features on their own profile.
        static Endpoint endorsements();
        static Endpoint follow(const QString& id, bool showReblogs, bool notify);
        static Endpoint unfollow(const QString& id);
        static Endpoint block(const QString& id, bool on);
        static Endpoint mute(const QString& id, bool notifications, int durationSeconds);
        static Endpoint unmute(const QString& id);
        static Endpoint relationships(const QStringList& ids);
        static Endpoint search(const QString& query, int limit);
        /// G76 — people the reader follows, for adding to a list.
        static Endpoint searchFollowing(const QString& query, int limit);
        /// G76 — the reader's lists this account is on.
        static Endpoint lists(const QString& id);
        /// G58 — multipart/form-data, with or without a picture.
        static Endpoint updateCredentials(const ProfileUpdate&);
        /// G58 — the server falls back to the picture it draws itself.
        static Endpoint removeAvatar();
        static Endpoint removeHeader();
        static Endpoint note(const QString& id, const QString& text);
        static Endpoint followers(const QString& id);
        static Endpoint following(const QString& id);
        static Endpoint featuredTags(const QString& id);
        static Endpoint listsContaining(const QString& id);
        static Endpoint endorse(const QString& id, bool on);
        /// 11 §2 — removing a follower is not blocking them, and the UI must
        /// not conflate the two.
        static Endpoint removeFromFollowers(const QString& id);
    };

    // -- Safety. 11 §2. -------------------------------------------------------
    struct moderation {
        /// The report sheet's only write. `forward` is offered solely when
        /// the account is remote, because forwarding to one's own instance is
        /// meaningless and the checkbox confuses.
        static Endpoint report(const QString& accountId, const QStringList& statusIds,
                               const QString& comment, bool forward,
                               const QString& category, const QStringList& ruleIds);
        static Endpoint blocks();
        static Endpoint mutes();
        static Endpoint domainBlocks();
        static Endpoint blockDomain(const QString& domain);
        static Endpoint unblockDomain(const QString& domain);
    };

    // -- Lists. 05 §10. -------------------------------------------------------
    struct lists {
        static Endpoint all();
        static Endpoint create(const QString& title, const QString& repliesPolicy,
                               bool exclusive);
        static Endpoint update(const QString& id, const QString& title,
                               const QString& repliesPolicy, bool exclusive);
        static Endpoint remove(const QString& id);
        static Endpoint accounts(const QString& id);
        static Endpoint addAccounts(const QString& id, const QStringList& accountIds);
        static Endpoint removeAccounts(const QString& id, const QStringList& accountIds);
    };

    // -- Discovery. 05 §8. ----------------------------------------------------
    struct discovery {
        static Endpoint trendingTags();
        static Endpoint trendingStatuses();
        static Endpoint trendingLinks();
        /// G74 — the server's profile directory.
        static Endpoint directory(const QString& order, bool local, int offset);
        static Endpoint suggestions(int limit);
        static Endpoint dismissSuggestion(const QString& accountId);
        static Endpoint followedTags();
        static Endpoint followTag(const QString& name, bool on);
        /// G75 — a hashtag: its recent use and whether the reader follows it.
        static Endpoint tag(const QString& name);
    };

    // -- Scheduled posts. 07 §7. ---------------------------------------------
    struct scheduled {
        static Endpoint all();
        static Endpoint fetch(const QString& id);
        static Endpoint reschedule(const QString& id, const QDateTime& when);
        static Endpoint cancel(const QString& id);
    };

    // -- Stories. 06 §6. Nextcloud Social only, capability-gated. -------------
    struct stories {
        static Endpoint carousel();
        static Endpoint mine();
        static Endpoint forAccount(const QString& accountId);
        static Endpoint create(const QString& mediaId, const QString& caption,
                               int durationSeconds);
        static Endpoint remove(const QString& id);
        static Endpoint markSeen(const QString& id);
        /// Answering one, and what one's own was answered. Pixelfed's v1.2
        /// routes: the story is a `sid` parameter, not part of the path.
        static constexpr int kMaxReaction = 20;
        static constexpr int kMaxReply = 500;
        static Endpoint react(const QString& id, const QString& emoji);
        static Endpoint reply(const QString& id, const QString& text);
        static Endpoint viewers(const QString& id);
        static Endpoint answers(const QString& id);
    };

    // -- Notifications --------------------------------------------------------
    struct notifications {
        static Endpoint listV2(const QStringList& types, const QStringList& excludeTypes);
        static Endpoint listV1(const QStringList& types, const QStringList& excludeTypes);
        static Endpoint unreadCountV2();
        static Endpoint unreadCountV1();
        static Endpoint groupAccounts(const QString& groupKey);
        static Endpoint policy();
        static Endpoint setPolicy(const QJsonObject&);
        static Endpoint requests();
        static Endpoint acceptRequest(const QString& id);
        static Endpoint dismissRequest(const QString& id);
    };

    // -- Instance and discovery ----------------------------------------------
    struct instance {
        static Endpoint v2();
        static Endpoint v1();
        static Endpoint rules();
        static Endpoint translationLanguages();
        static Endpoint customEmojis();
        static Endpoint preferences();
    };

    // -- Wellbeing: the break reminder (Aloha Social only) --------------------
    /// The person's own break-reminder length, stored per user on an Aloha
    /// Social server and read through /api/v1/preferences as well. Both
    /// answer {"minutes": N}; every other server 404s. 02 §8.
    struct wellbeing {
        static Endpoint breakReminder();
        static Endpoint setBreakReminder(int minutes);
    };

    // -- OAuth ----------------------------------------------------------------
    struct oauth {
        static Endpoint registerApp(const QString& clientName,
                                    const QStringList& redirectUris,
                                    const QString& scopes, const QString& website);
        static Endpoint token(const QJsonObject& form);
        static Endpoint revoke(const QString& clientId, const QString& clientSecret,
                               const QString& token);
        static Endpoint verifyApp();
    };

    // -- Announcements. G17. --------------------------------------------------
    struct announcements {
        /// The current ones, read and unread; dismissed ones carry read=true.
        static Endpoint list();
        static Endpoint dismiss(const QString& id);
        /// A Unicode emoji or a custom emoji's shortcode, percent-encoded
        /// into the path.
        static Endpoint addReaction(const QString& id, const QString& emoji);
        static Endpoint removeReaction(const QString& id, const QString& emoji);
    };

    // -- Search, markers, filters, media --------------------------------------
    struct misc {
        static Endpoint search(const QString& query, const QString& type, bool resolve,
                               int limit);
        /// G73 — one scope, paged.
        static Endpoint search(const QString& query, const QString& type, bool resolve,
                               int limit, int offset);
        static Endpoint markers(const QStringList& timelines);
        static Endpoint setMarkers(const QString& homeLastRead,
                                   const QString& notificationsLastRead);
        static Endpoint filtersV2();
        static Endpoint createFilter(const QJsonObject&);
        static Endpoint updateFilter(const QString& id, const QJsonObject&);
        static Endpoint removeFilter(const QString& id);
        /// G79 — one post into a filter.
        static Endpoint addFilterStatus(const QString& filterId, const QString& statusId);
        static Endpoint followRequests();
        static Endpoint authorizeFollowRequest(const QString& accountId);
        static Endpoint rejectFollowRequest(const QString& accountId);
        static Endpoint setPreferences(const QJsonObject&);
        /// 07 §4 — polls a 202'd attachment for readiness. A GET, unlike
        /// uploadedMedia() below, which is the alt-text write.
        static Endpoint mediaStatus(const QString& id);
        static Endpoint uploadedMedia(const QString& id, const QString& description,
                                      const QString& focus = {});
        static Endpoint mediaFromNextcloudFile(const QString& path,
                                               const QString& description);
    };
};

}  // namespace aloha::network
