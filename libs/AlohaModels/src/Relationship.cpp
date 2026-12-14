// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Relationship.h"

namespace aloha::models {

Decoded<Relationship> Relationship::fromJson(const QJsonObject& o)
{
    Relationship r;
    r.id = readId(o[u"id"]);
    if (r.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    r.following   = readBool(o[u"following"]);
    r.followedBy  = readBool(o[u"followed_by"]);
    r.requested   = readBool(o[u"requested"]);
    r.requestedBy = readBool(o[u"requested_by"]);
    r.blocking    = readBool(o[u"blocking"]);
    r.blockedBy   = readBool(o[u"blocked_by"]);
    r.muting      = readBool(o[u"muting"]);
    r.mutingeNotifications = readBool(o[u"muting_notifications"]);
    r.domainBlocking = readBool(o[u"domain_blocking"]);
    r.endorsed       = readBool(o[u"endorsed"]);
    r.showingReblogs = readBool(o[u"showing_reblogs"], true);
    r.notifying      = readBool(o[u"notifying"]);
    r.note           = readString(o[u"note"]);
    return r;
}

QJsonObject Relationship::toJson() const
{
    QJsonObject o;
    o[u"_v"] = 1;
    o[u"id"] = id;
    o[u"following"]       = following;
    o[u"followed_by"]     = followedBy;
    o[u"requested"]       = requested;
    o[u"blocking"]        = blocking;
    o[u"muting"]          = muting;
    o[u"domain_blocking"] = domainBlocking;
    o[u"showing_reblogs"] = showingReblogs;
    o[u"notifying"]       = notifying;
    o[u"note"]            = note;
    return o;
}

}  // namespace aloha::models
