// SPDX-License-Identifier: MIT
#include "aloha/models/Status.h"

namespace aloha::models {

Decoded<Mention> Mention::fromJson(const QJsonObject& o)
{
    Mention m;
    m.id = readId(o[u"id"]);
    m.username = readString(o[u"username"]);
    m.acct     = readString(o[u"acct"], m.username);
    m.url      = readUrl(o[u"url"]).value_or(QUrl{});
    if (m.acct.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/acct"),
                                           QStringLiteral("missing")});
    }
    return m;
}

int Tag::totalUses() const
{
    int total = 0;
    for (const TagHistoryEntry& e : history) {
        total += e.uses;
    }
    return total;
}

Decoded<Tag> Tag::fromJson(const QJsonObject& o)
{
    Tag t;
    t.name = readString(o[u"name"]);
    if (t.name.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/name"),
                                           QStringLiteral("missing")});
    }
    t.url       = readUrl(o[u"url"]).value_or(QUrl{});
    t.following = readBool(o[u"following"]);
    for (const QJsonValue& v : readArray(o[u"history"])) {
        const QJsonObject h = readObject(v);
        TagHistoryEntry e;
        e.day      = readString(h[u"day"]);
        e.uses     = readInt(h[u"uses"]);
        e.accounts = readInt(h[u"accounts"]);
        t.history.push_back(e);
    }
    return t;
}

Decoded<Poll> Poll::fromJson(const QJsonObject& o)
{
    Poll p;
    p.id = readId(o[u"id"]);
    if (p.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    p.expiresAt   = readDateTime(o[u"expires_at"]);
    p.expired     = readBool(o[u"expired"]);
    p.multiple    = readBool(o[u"multiple"]);
    p.votesCount  = readInt(o[u"votes_count"]);
    if (o.contains(u"voters_count") && !o[u"voters_count"].isNull()) {
        p.votersCount = readInt(o[u"voters_count"]);
    }
    p.voted = readBool(o[u"voted"]);
    for (const QJsonValue& v : readArray(o[u"own_votes"])) {
        p.ownVotes.push_back(readInt(v));
    }
    for (const QJsonValue& v : readArray(o[u"options"])) {
        const QJsonObject oo = readObject(v);
        PollOption option;
        option.title = readString(oo[u"title"]);
        // null votes_count means the server is hiding totals until expiry.
        if (oo.contains(u"votes_count") && !oo[u"votes_count"].isNull()) {
            option.votesCount = readInt(oo[u"votes_count"]);
        }
        p.options.push_back(option);
    }
    p.emojis = lossyArray<CustomEmoji>(readArray(o[u"emojis"]));
    return p;
}

QJsonObject Poll::toJson() const
{
    QJsonObject o;
    o[u"_v"] = 1;
    o[u"id"] = id;
    o[u"expired"]     = expired;
    o[u"multiple"]    = multiple;
    o[u"votes_count"] = votesCount;
    o[u"voted"]       = voted;
    if (expiresAt) { o[u"expires_at"] = expiresAt->toString(Qt::ISODateWithMs); }
    QJsonArray opts;
    for (const PollOption& option : options) {
        QJsonObject oo;
        oo[u"title"] = option.title;
        if (option.votesCount) { oo[u"votes_count"] = *option.votesCount; }
        opts.append(oo);
    }
    o[u"options"] = opts;
    return o;
}

Decoded<Card> Card::fromJson(const QJsonObject& o)
{
    Card c;
    const auto url = readUrl(o[u"url"]);
    if (!url) {
        return std::unexpected(DecodeError{QStringLiteral("/url"),
                                           QStringLiteral("missing or invalid")});
    }
    c.url          = *url;
    c.title        = readString(o[u"title"]);
    c.description  = readString(o[u"description"]);
    c.kind         = readString(o[u"type"], QStringLiteral("link"));
    c.authorName   = readString(o[u"author_name"]);
    c.providerName = readString(o[u"provider_name"]);
    c.image        = readUrl(o[u"image"]);
    c.blurhash     = readString(o[u"blurhash"]);
    c.width        = readInt(o[u"width"]);
    c.height       = readInt(o[u"height"]);
    return c;
}

QJsonObject Card::toJson() const
{
    QJsonObject o;
    o[u"_v"]    = 1;
    o[u"url"]   = url.toString();
    o[u"title"] = title;
    o[u"description"]   = description;
    o[u"type"]          = kind;
    o[u"provider_name"] = providerName;
    if (image) { o[u"image"] = image->toString(); }
    o[u"blurhash"] = blurhash;
    o[u"width"]    = width;
    o[u"height"]   = height;
    return o;
}

Decoded<Reaction> Reaction::fromJson(const QJsonObject& o)
{
    Reaction r;
    r.name = readString(o[u"name"]);
    if (r.name.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/name"),
                                           QStringLiteral("missing")});
    }
    r.count = readInt(o[u"count"]);
    r.me    = readBool(o[u"me"]);
    r.url   = readUrl(o[u"url"]);
    return r;
}

Decoded<Status> Status::fromJson(const QJsonObject& o)
{
    Status s;
    s.id = readId(o[u"id"]);
    if (s.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    s.uri       = readString(o[u"uri"]);
    s.url       = readUrl(o[u"url"]);
    s.createdAt = readDateTime(o[u"created_at"]);
    s.editedAt  = readDateTime(o[u"edited_at"]);
    s.content     = readString(o[u"content"]);
    s.spoilerText = readString(o[u"spoiler_text"]);

    s.visibilityRaw = readString(o[u"visibility"]);
    s.visibility    = visibilityFromString(s.visibilityRaw);
    s.sensitive     = readBool(o[u"sensitive"]);
    s.language      = readString(o[u"language"]);

    s.repliesCount    = readInt(o[u"replies_count"]);
    s.reblogsCount    = readInt(o[u"reblogs_count"]);
    s.favouritesCount = readInt(o[u"favourites_count"]);

    s.favourited = readBool(o[u"favourited"]);
    s.reblogged  = readBool(o[u"reblogged"]);
    s.bookmarked = readBool(o[u"bookmarked"]);
    s.pinned     = readBool(o[u"pinned"]);
    s.muted      = readBool(o[u"muted"]);

    if (const QString v = readId(o[u"in_reply_to_id"]); !v.isEmpty()) {
        s.inReplyToId = v;
    }
    if (const QString v = readId(o[u"in_reply_to_account_id"]); !v.isEmpty()) {
        s.inReplyToAccountId = v;
    }
    if (const QString v = readId(o[u"quote_id"]); !v.isEmpty()) {
        s.quoteOfId = v;
    }

    // The account is the one field whose absence really is fatal: a status
    // with no author cannot be rendered as a row at all.
    auto account = Account::fromJson(readObject(o[u"account"]));
    if (!account) {
        return std::unexpected(DecodeError{QStringLiteral("/account")
                                               + account.error().pointer,
                                           account.error().reason});
    }
    s.account = std::move(account.value());

    if (o.contains(u"reblog") && o[u"reblog"].isObject()) {
        auto inner = Status::fromJson(o[u"reblog"].toObject());
        if (inner) {
            s.reblog = std::make_shared<const Status>(std::move(inner.value()));
        }
        // A boost whose target failed to decode degrades to a plain row rather
        // than taking the whole page down with it.
    }

    s.attachments = lossyArray<MediaAttachment>(readArray(o[u"media_attachments"]));
    s.mentions    = lossyArray<Mention>(readArray(o[u"mentions"]));
    s.tags        = lossyArray<Tag>(readArray(o[u"tags"]));
    s.emojis      = lossyArray<CustomEmoji>(readArray(o[u"emojis"]));
    s.reactions   = lossyArray<Reaction>(readArray(o[u"reactions"]));

    // 04 §2 rule 2: poll is present-or-null on Nextcloud Social and may be
    // absent elsewhere. Both mean "no poll".
    if (o.contains(u"poll") && o[u"poll"].isObject()) {
        if (auto p = Poll::fromJson(o[u"poll"].toObject())) {
            s.poll = std::move(p.value());
        }
    }
    if (o.contains(u"card") && o[u"card"].isObject()) {
        if (auto c = Card::fromJson(o[u"card"].toObject())) {
            s.card = std::move(c.value());
        }
    }
    if (o.contains(u"dislikes_count") && !o[u"dislikes_count"].isNull()) {
        s.dislikesCount = readInt(o[u"dislikes_count"]);
    }
    return s;
}

QJsonObject Status::toJson() const
{
    QJsonObject o;
    o[u"_v"]  = 1;
    o[u"id"]  = id;
    o[u"uri"] = uri;
    if (url)       { o[u"url"] = url->toString(); }
    if (createdAt) { o[u"created_at"] = createdAt->toString(Qt::ISODateWithMs); }
    if (editedAt)  { o[u"edited_at"]  = editedAt->toString(Qt::ISODateWithMs); }
    o[u"content"]      = content;
    o[u"spoiler_text"] = spoilerText;
    o[u"visibility"]   = visibilityRaw;
    o[u"sensitive"]    = sensitive;
    o[u"language"]     = language;
    o[u"replies_count"]    = repliesCount;
    o[u"reblogs_count"]    = reblogsCount;
    o[u"favourites_count"] = favouritesCount;
    o[u"favourited"] = favourited;
    o[u"reblogged"]  = reblogged;
    o[u"bookmarked"] = bookmarked;
    o[u"pinned"]     = pinned;
    o[u"account"]    = account.toJson();
    QJsonArray atts;
    for (const MediaAttachment& a : attachments) { atts.append(a.toJson()); }
    o[u"media_attachments"] = atts;
    if (poll) { o[u"poll"] = poll->toJson(); }
    if (card) { o[u"card"] = card->toJson(); }
    return o;
}

}  // namespace aloha::models
