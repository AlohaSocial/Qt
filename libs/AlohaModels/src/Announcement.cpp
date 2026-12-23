// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Announcement.h"

namespace aloha::models {

Decoded<Announcement> Announcement::fromJson(const QJsonObject& o)
{
    Announcement a;
    a.id = readId(o[u"id"]);
    if (a.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"), QStringLiteral("missing")});
    }
    a.content     = readString(o[u"content"]);
    a.startsAt    = readDateTime(o[u"starts_at"]);
    a.endsAt      = readDateTime(o[u"ends_at"]);
    a.allDay      = readBool(o[u"all_day"]);
    a.publishedAt = readDateTime(o[u"published_at"]);
    a.updatedAt   = readDateTime(o[u"updated_at"]);
    a.read        = readBool(o[u"read"]);
    for (const QJsonValue& v : readArray(o[u"reactions"])) {
        const QJsonObject r = readObject(v);
        AnnouncementReaction reaction;
        reaction.name  = readString(r[u"name"]);
        reaction.count = readInt(r[u"count"]);
        reaction.me    = readBool(r[u"me"]);
        reaction.url   = readMediaUrl(r[u"url"]);
        if (!reaction.name.isEmpty()) {
            a.reactions.append(reaction);
        }
    }
    return a;
}

}  // namespace aloha::models
