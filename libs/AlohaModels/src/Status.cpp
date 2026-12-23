// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Status.h"

#include "aloha/models/SafeText.h"

namespace aloha::models {

Decoded<Mention> Mention::fromJson(const QJsonObject& o)
{
    Mention m;
    m.id = readId(o[u"id"]);
    m.username = withoutBidiControls(readString(o[u"username"]), BidiScope::All);
    m.acct     = withoutBidiControls(readString(o[u"acct"], m.username), BidiScope::All);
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
    if (votersCount) { o[u"voters_count"] = *votersCount; }
    QJsonArray own;
    for (const int choice : ownVotes) { own.append(choice); }
    o[u"own_votes"] = own;
    QJsonArray custom;
    for (const CustomEmoji& e : emojis) {
        custom.append(QJsonObject{{QStringLiteral("shortcode"), e.shortcode},
                                  {QStringLiteral("url"), e.url.toString()},
                                  {QStringLiteral("static_url"), e.staticUrl.toString()}});
    }
    o[u"emojis"] = custom;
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
    c.title        = safeName(readString(o[u"title"]));
    c.description  = readString(o[u"description"]);
    c.kind         = readString(o[u"type"], QStringLiteral("link"));
    c.authorName   = safeName(readString(o[u"author_name"]));
    c.providerName = safeName(readString(o[u"provider_name"]));
    c.image        = readMediaUrl(o[u"image"]);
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
    o[u"author_name"]   = authorName;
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
    r.url   = readMediaUrl(o[u"url"]);
    return r;
}

QJsonObject Reaction::toJson() const
{
    QJsonObject o;
    o[u"name"]  = name;
    o[u"count"] = count;
    o[u"me"]    = me;
    if (url) { o[u"url"] = url->toString(); }
    return o;
}

namespace {

const QStringList kSocialKeys{
    QStringLiteral("place"),        QStringLiteral("tagged_people"),    QStringLiteral("interest"),
    QStringLiteral("quote_approval"), QStringLiteral("reply_policy"),   QStringLiteral("hidden_by_author"),
    QStringLiteral("can_hide"),     QStringLiteral("video")};

/// The keys of `kSocialKeys` that say something: most posts have none.
QJsonObject readSocial(const QJsonObject& o)
{
    QJsonObject out;
    for (const QString& key : kSocialKeys) {
        const QJsonValue v = o.value(key);
        if (v.isUndefined() || v.isNull() || (v.isBool() && !v.toBool())
            || (v.isArray() && v.toArray().isEmpty()) || (v.isObject() && v.toObject().isEmpty())
            || (v.isString() && v.toString().isEmpty())) {
            continue;
        }
        out.insert(key, v);
    }
    return out;
}

}  // namespace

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
    for (const QJsonValue& v : readArray(o[u"filtered"])) {
        if (auto f = FilterV2::fromJson(readObject(v[u"filter"]))) {
            s.filtered.append(std::move(f.value()));
        }
    }
    s.spoilerText = readString(o[u"spoiler_text"]);

    s.visibilityRaw = readString(o[u"visibility"]);
    s.visibility    = visibilityFromString(s.visibilityRaw);
    s.sensitive     = readBool(o[u"sensitive"]);
    s.language      = readString(o[u"language"]);
    s.event         = StatusEvent::fromJson(o[u"event"]);
    s.social        = readSocial(o);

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
    // Two shapes: Mastodon 4.4's {state, quoted_status | quoted_status_id},
    // and the quoted status itself on servers that embed it bare.
    if (o.contains(u"quote") && o[u"quote"].isObject()) {
        const QJsonObject quote = o[u"quote"].toObject();
        const bool wrapped = quote.contains(u"state") || quote.contains(u"quoted_status")
                          || quote.contains(u"quoted_status_id");
        if (wrapped) {
            s.quoteState = readString(quote[u"state"]);
            if (quote[u"quoted_status"].isObject()) {
                if (auto inner = Status::fromJson(quote[u"quoted_status"].toObject())) {
                    s.quote = std::make_shared<const Status>(std::move(inner.value()));
                }
            }
            if (const QString v = readId(quote[u"quoted_status_id"]);
                !v.isEmpty() && !s.quoteOfId) {
                s.quoteOfId = v;
            }
        } else if (auto inner = Status::fromJson(quote)) {
            s.quote = std::make_shared<const Status>(std::move(inner.value()));
        }
        if (s.quote && !s.quoteOfId) {
            s.quoteOfId = s.quote->id;
        }
    }
    if (o.contains(u"application") && o[u"application"].isObject()) {
        const QJsonObject app = o[u"application"].toObject();
        StatusApplication application;
        application.name = readString(app[u"name"]).trimmed();
        application.website = readUrl(app[u"website"]);
        if (!application.name.isEmpty()) {
            s.application = std::move(application);
        }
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

std::optional<StatusEvent> StatusEvent::fromJson(const QJsonValue& value)
{
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject o = value.toObject();
    StatusEvent e;
    e.name = safeName(readString(o[u"name"]));
    e.start = readDateTime(o[u"start_time"]);
    e.end = readDateTime(o[u"end_time"]);
    e.location = safeName(readString(o[u"location"]));
    e.status = readString(o[u"status"]);
    e.participationUrl = readUrl(o[u"participation_url"]);
    if (!e.start) {
        return std::nullopt;   // the server sends none without a start
    }
    return e;
}

QJsonObject StatusEvent::toJson() const
{
    QJsonObject o;
    o[u"name"] = name;
    if (start) { o[u"start_time"] = start->toString(Qt::ISODate); }
    if (end) { o[u"end_time"] = end->toString(Qt::ISODate); }
    o[u"location"] = location;
    if (!status.isEmpty()) { o[u"status"] = status; }
    if (participationUrl) { o[u"participation_url"] = participationUrl->toString(); }
    return o;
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
    if (event) { o[u"event"] = event->toJson(); }
    if (!reactions.isEmpty()) {
        QJsonArray list;
        for (const Reaction& r : reactions) { list.append(r.toJson()); }
        o[u"reactions"] = list;
    }
    for (auto it = social.begin(); it != social.end(); ++it) { o[it.key()] = it.value(); }
    o[u"muted"] = muted;
    if (inReplyToId) { o[u"in_reply_to_id"] = *inReplyToId; }
    if (inReplyToAccountId) { o[u"in_reply_to_account_id"] = *inReplyToAccountId; }
    if (quoteOfId) { o[u"quote_id"] = *quoteOfId; }
    if (quote) {
        QJsonObject wrapped;
        if (!quoteState.isEmpty()) {
            wrapped[u"state"] = quoteState;
        }
        wrapped[u"quoted_status"] = quote->toJson();
        o[u"quote"] = wrapped;
    }
    if (application) {
        QJsonObject app;
        app[u"name"] = application->name;
        if (application->website) {
            app[u"website"] = application->website->toString();
        }
        o[u"application"] = app;
    }
    return o;
}

Decoded<StatusEdit> StatusEdit::fromJson(const QJsonObject& o)
{
    StatusEdit e;
    e.content     = readString(o[u"content"]);
    e.spoilerText = readString(o[u"spoiler_text"]);
    e.sensitive   = readBool(o[u"sensitive"]);
    e.createdAt   = readDateTime(o[u"created_at"]);
    if (auto account = Account::fromJson(readObject(o[u"account"]))) {
        e.account = std::move(account.value());
    }
    e.attachments = lossyArray<MediaAttachment>(readArray(o[u"media_attachments"]));
    e.emojis      = lossyArray<CustomEmoji>(readArray(o[u"emojis"]));
    if (o[u"poll"].isObject()) {
        for (const QJsonValue& v : readArray(o[u"poll"].toObject()[u"options"])) {
            e.pollOptions.append(readString(readObject(v)[u"title"]));
        }
    }
    return e;
}

}  // namespace aloha::models
