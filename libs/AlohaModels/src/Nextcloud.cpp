// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Nextcloud.h"

namespace aloha::models {

QDateTime Story::effectiveExpiry() const
{
    const QDateTime created = createdAt.value_or(QDateTime::currentDateTimeUtc());
    const QDateTime ceiling = created.addSecs(kMaxLifetimeSeconds);
    // The hard ceiling wins over whatever the server said, in both directions:
    // a server that offers 48 hours does not get to keep a story that long.
    if (!expiresAt) {
        return ceiling;
    }
    return std::min(*expiresAt, ceiling);
}

bool Story::isExpired(const QDateTime& now) const
{
    return effectiveExpiry() <= now;
}

Decoded<Story> Story::fromJson(const QJsonObject& o)
{
    Story s;
    s.id = readId(o[u"id"]);
    if (s.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    if (auto a = Account::fromJson(readObject(o[u"account"]))) {
        s.account = std::move(a.value());
    }
    s.mediaUrl   = readMediaUrl(o[u"media_url"]).value_or(QUrl{});
    s.previewUrl = readMediaUrl(o[u"preview_url"]);
    s.caption    = readString(o[u"caption"]);
    s.kind       = attachmentKindFromString(readString(o[u"type"],
                                                       QStringLiteral("image")));
    s.durationSeconds = std::clamp(readInt(o[u"duration"], 5), kMinDuration, kMaxDuration);
    s.seen      = readBool(o[u"seen"]);
    if (o.contains(u"view_count") && !o[u"view_count"].isNull()) {
        s.viewCount = readInt(o[u"view_count"]);
    }
    s.createdAt = readDateTime(o[u"created_at"]);
    s.expiresAt = readDateTime(o[u"expires_at"]);
    return s;
}

bool StoryCarouselEntry::hasUnseen() const
{
    for (const Story& s : stories) {
        if (!s.seen) {
            return true;
        }
    }
    return false;
}

double WatchPosition::fraction() const
{
    return duration > 0.0 ? position / duration : 0.0;
}

bool WatchPosition::isContinuable() const
{
    return position >= kMinReportableSeconds && fraction() < kForgetFraction;
}

Decoded<WatchPosition> WatchPosition::fromJson(const QJsonObject& o)
{
    WatchPosition w;
    w.statusId = readId(o[u"status_id"]);
    if (w.statusId.isEmpty()) {
        w.statusId = readId(o[u"id"]);
    }
    if (w.statusId.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/status_id"),
                                           QStringLiteral("missing")});
    }
    w.position  = readDouble(o[u"position"]);
    w.duration  = readDouble(o[u"duration"]);
    w.updatedAt = readDateTime(o[u"updated_at"]);
    return w;
}

QJsonObject WatchPosition::toJson() const
{
    QJsonObject o;
    o[u"status_id"] = statusId;
    o[u"position"]  = position;
    o[u"duration"]  = duration;
    return o;
}

Decoded<ContinueWatchingItem> ContinueWatchingItem::fromJson(const QJsonObject& o)
{
    ContinueWatchingItem item;
    auto s = Status::fromJson(readObject(o[u"status"]));
    if (!s) {
        // Some deployments inline the status fields rather than nesting them.
        s = Status::fromJson(o);
        if (!s) {
            return std::unexpected(s.error());
        }
    }
    item.status = std::move(s.value());
    if (auto w = WatchPosition::fromJson(o)) {
        item.position = std::move(w.value());
    }
    item.position.statusId = item.status.id;
    return item;
}

}  // namespace aloha::models
