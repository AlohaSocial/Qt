// SPDX-License-Identifier: MIT
#pragma once

#include "aloha/models/Account.h"
#include "aloha/models/Enums.h"
#include "aloha/models/MediaAttachment.h"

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

    /// 06 §3: a federated PeerTube video carries this and the server serves no
    /// route to write one — DislikeService is wired to no controller. Shown as
    /// a count, never as a button.
    std::optional<int> dislikesCount;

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

}  // namespace aloha::models
