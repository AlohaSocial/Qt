// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Account.h"
#include "aloha/models/Enums.h"
#include "aloha/models/Filter.h"
#include "aloha/models/MediaAttachment.h"

#include <QJsonObject>

#include <memory>

namespace aloha::models {

struct Mention {
    QString id;
    QString username;
    QString acct;
    QUrl    url;

    static Decoded<Mention> fromJson(const QJsonObject&);
};

struct TagHistoryEntry {
    QString day;
    int     uses     = 0;
    int     accounts = 0;
};

struct Tag {
    QString name;
    QUrl    url;
    bool    following = false;
    /// 05 §8: Nextcloud Social's history carries a single bucket and accounts
    /// is always 0. Do not draw a sparkline from one point or claim a
    /// participant count — show uses only.
    QList<TagHistoryEntry> history;

    [[nodiscard]] bool historyIsPlottable() const { return history.size() > 1; }
    [[nodiscard]] int  totalUses() const;

    static Decoded<Tag> fromJson(const QJsonObject&);
};

struct PollOption {
    QString title;
    std::optional<int> votesCount;
};

struct Poll {
    QString id;
    std::optional<QDateTime> expiresAt;
    bool expired  = false;
    bool multiple = false;
    int  votesCount  = 0;
    std::optional<int> votersCount;
    bool voted = false;
    QList<int> ownVotes;
    QList<PollOption> options;
    QList<CustomEmoji> emojis;

    static Decoded<Poll> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct Card {
    QUrl    url;
    QString title;
    QString description;
    QString kind;            // link | photo | video | rich
    QString authorName;
    QString providerName;
    std::optional<QUrl> image;
    QString blurhash;
    int width  = 0;
    int height = 0;

    static Decoded<Card> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

/// A Nextcloud Social emoji reaction. Behind capabilities.emojiReactions.
struct Reaction {
    QString name;
    int     count = 0;
    bool    me    = false;
    std::optional<QUrl> url;

    static Decoded<Reaction> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

/// The app a post was written with — "via <name>" under an opened post.
struct StatusApplication {
    QString name;
    std::optional<QUrl> website;
};

/// G44 — {name, start_time, end_time, location, status, participation_url}.
struct StatusEvent {
    QString name;
    std::optional<QDateTime> start;
    std::optional<QDateTime> end;
    QString location;
    /// confirmed, tentative, cancelled, or empty.
    QString status;
    std::optional<QUrl> participationUrl;

    static std::optional<StatusEvent> fromJson(const QJsonValue&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct Status {
    QString id;
    QString uri;
    std::optional<QUrl> url;
    std::optional<QDateTime> createdAt;
    std::optional<QDateTime> editedAt;

    QString content;          // raw HTML; 04 §2 rule 6 — never parsed at decode
    QString spoilerText;

    Visibility visibility = Visibility::Unknown;
    QString    visibilityRaw;
    bool       sensitive = false;
    QString    language;

    int  repliesCount    = 0;
    int  reblogsCount    = 0;
    int  favouritesCount = 0;

    bool favourited = false;
    bool reblogged  = false;
    bool bookmarked = false;
    bool pinned     = false;
    bool muted      = false;

    std::optional<QString> inReplyToId;
    std::optional<QString> inReplyToAccountId;
    std::optional<QString> quoteOfId;
    /// The quoted post, where the server embeds it: Mastodon 4.4's
    /// `quote: {state, quoted_status}`, or the status itself on servers that
    /// send it bare. Absent when only `quote_id` came, in which case the row
    /// fetches it. Cached as a post of its own, like a boost's target.
    std::shared_ptr<const Status> quote;
    /// `quote.state`: accepted, pending, rejected, revoked, deleted,
    /// unauthorized. Empty where the server sent no state.
    QString quoteState;
    std::optional<StatusApplication> application;

    Account account;

    /// A boost. Held by shared_ptr because Status is self-referential and a
    /// reblog's payload is itself a full Status.
    std::shared_ptr<const Status> reblog;

    QList<MediaAttachment> attachments;
    QList<Mention>     mentions;
    QList<Tag>         tags;
    QList<CustomEmoji> emojis;
    QList<Reaction>    reactions;

    std::optional<Poll> poll;
    std::optional<Card> card;
    /// G44 — an event the post announces (Nextcloud Social's `event`, from
    /// ActivityPub Event objects: Mobilizon, Gancio, Friendica).
    std::optional<StatusEvent> event;

    /// What only Nextcloud Social says of a post, as it sent it: `place`,
    /// `tagged_people`, `interest` (why For you shows it), `quote_approval`,
    /// `reply_policy`, `hidden_by_author`, `can_hide` and `video`. Only the
    /// keys that hold something; empty elsewhere. The pages that use them
    /// read them from here (TimelineModel's `social`).
    QJsonObject social;

    /// 06 §3: a federated PeerTube video carries this and the server serves no
    /// route to write one — DislikeService is wired to no controller. Shown as
    /// a count, never as a button.
    std::optional<int> dislikesCount;
    /// The filters the server says this post matches, as it was sent. Not
    /// cached: the next read brings today's.
    QList<FilterV2> filtered;

    [[nodiscard]] bool isBoost() const { return reblog != nullptr; }
    /// The status whose content should be rendered: a boost renders its target.
    [[nodiscard]] const Status& displayed() const
    {
        return reblog ? *reblog : *this;
    }
    [[nodiscard]] bool hasContentWarning() const { return !spoilerText.trimmed().isEmpty(); }

    static Decoded<Status> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

/// 05 §5 — one version of an edited post, from /api/v1/statuses/:id/history.
/// The server lists them oldest first; the last is the current version.
struct StatusEdit {
    QString content;
    QString spoilerText;
    bool    sensitive = false;
    std::optional<QDateTime> createdAt;
    Account account;
    QList<MediaAttachment> attachments;
    QList<CustomEmoji> emojis;
    /// The poll's options as they read in this version, where it had one.
    QStringList pollOptions;

    static Decoded<StatusEdit> fromJson(const QJsonObject&);
};

}  // namespace aloha::models
