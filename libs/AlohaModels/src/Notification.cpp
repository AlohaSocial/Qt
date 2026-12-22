// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Notification.h"

namespace aloha::models {

namespace {

/// The same four objects in both versions of the API.
void readDetails(const QJsonObject& o, Notification& n)
{
    if (const QJsonValue v = o[u"moderation_warning"]; v.isObject()) {
        const QJsonObject w = v.toObject();
        n.warning = AccountWarning{readId(w[u"id"]), readString(w[u"action"]), readString(w[u"text"]),
                                   readString(readObject(w[u"appeal"])[u"state"])};
    }
    if (const QJsonValue v = o[u"event"]; v.isObject()) {
        const QJsonObject e = v.toObject();
        SeveranceEvent event{readString(e[u"type"]), readString(e[u"target_name"]),
                             readInt(e[u"followers_count"]), readInt(e[u"following_count"])};
        if (event.followersLost == 0 && event.followingLost == 0) {
            // Mastodon 4.3's betas sent one total.
            event.followingLost = readInt(e[u"relationships_count"]);
        }
        n.severance = event;
    }
    if (const QJsonValue v = o[u"report"]; v.isObject()) {
        const QJsonObject r = v.toObject();
        ReportNotice report{readId(r[u"id"]), readString(r[u"comment"]), {}};
        if (const auto target = Account::fromJson(readObject(r[u"target_account"]))) {
            report.targetName = target->bestName();
        }
        n.report = report;
    }
    n.year = readInt(readObject(o[u"annual_report"])[u"year"]);
}

}  // namespace

bool Notification::groupable() const
{
    // 05 §7 — mentions never group; polls, edits and moderation decisions
    // never group. Everything else may.
    switch (kind) {
    case NotificationKind::Mention:
    case NotificationKind::Poll:
    case NotificationKind::Update:
    case NotificationKind::ModerationWarning:
    case NotificationKind::SeveredRelationships:
        return false;
    default:
        return true;
    }
}

const Account* Notification::primaryAccount() const
{
    return sampleAccounts.isEmpty() ? nullptr : &sampleAccounts.front();
}

Decoded<Notification> Notification::fromJson(const QJsonObject& o)
{
    Notification n;
    n.id = readId(o[u"id"]);
    if (n.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    n.kindRaw   = readString(o[u"type"]);
    n.kind      = notificationKindFromString(n.kindRaw);
    n.createdAt = readDateTime(o[u"created_at"]);
    n.newestId  = n.id;
    n.oldestId  = n.id;

    if (auto a = Account::fromJson(readObject(o[u"account"]))) {
        n.sampleAccounts.push_back(std::move(a.value()));
    }
    if (o.contains(u"status") && o[u"status"].isObject()) {
        if (auto s = Status::fromJson(o[u"status"].toObject())) {
            n.status = std::move(s.value());
        }
    }
    readDetails(o, n);
    return n;
}

Decoded<Notification> Notification::fromGroupedJson(
    const QJsonObject& group, const QHash<QString, Account>& accounts,
    const QHash<QString, Status>& statuses)
{
    Notification n;
    n.id = readString(group[u"group_key"]);
    if (n.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/group_key"),
                                           QStringLiteral("missing")});
    }
    n.isGroup    = true;
    n.kindRaw    = readString(group[u"type"]);
    n.kind       = notificationKindFromString(n.kindRaw);
    n.createdAt  = readDateTime(group[u"latest_page_notification_at"]);
    n.groupCount = readInt(group[u"notifications_count"], 1);
    n.newestId   = readId(group[u"most_recent_notification_id"]);
    n.oldestId   = readId(group[u"page_min_id"]);
    if (n.oldestId.isEmpty()) {
        n.oldestId = n.newestId;
    }

    // v2 returns accounts and statuses out of band, keyed by id, so the
    // payload carries each account once however many groups reference it.
    for (const QJsonValue& v : readArray(group[u"sample_account_ids"])) {
        const QString id = readId(v);
        if (const auto it = accounts.constFind(id); it != accounts.constEnd()) {
            n.sampleAccounts.push_back(*it);
        }
    }
    const QString statusId = readId(group[u"status_id"]);
    if (!statusId.isEmpty()) {
        if (const auto it = statuses.constFind(statusId); it != statuses.constEnd()) {
            n.status = *it;
        }
    }
    readDetails(group, n);
    return n;
}

Decoded<NotificationPolicy> NotificationPolicy::fromJson(const QJsonObject& o)
{
    NotificationPolicy p;
    const QString accept = QStringLiteral("accept");
    p.forNotFollowing    = readString(o[u"for_not_following"], accept);
    p.forNotFollowers    = readString(o[u"for_not_followers"], accept);
    p.forNewAccounts     = readString(o[u"for_new_accounts"], accept);
    p.forPrivateMentions = readString(o[u"for_private_mentions"], accept);
    p.forLimitedAccounts = readString(o[u"for_limited_accounts"], accept);
    return p;
}

QJsonObject NotificationPolicy::toJson() const
{
    QJsonObject o;
    o[u"for_not_following"]    = forNotFollowing;
    o[u"for_not_followers"]    = forNotFollowers;
    o[u"for_new_accounts"]     = forNewAccounts;
    o[u"for_private_mentions"] = forPrivateMentions;
    o[u"for_limited_accounts"] = forLimitedAccounts;
    return o;
}

Decoded<NotificationRequest> NotificationRequest::fromJson(const QJsonObject& o)
{
    NotificationRequest r;
    r.id = readId(o[u"id"]);
    if (r.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    auto a = Account::fromJson(readObject(o[u"account"]));
    if (!a) {
        return std::unexpected(a.error());
    }
    r.account = std::move(a.value());
    r.notificationsCount = readInt(o[u"notifications_count"]);
    if (o.contains(u"last_status") && o[u"last_status"].isObject()) {
        if (auto s = Status::fromJson(o[u"last_status"].toObject())) {
            r.lastStatus = std::move(s.value());
        }
    }
    return r;
}

Decoded<Marker> Marker::fromJson(const QJsonObject& o)
{
    Marker m;
    m.lastReadId = readId(o[u"last_read_id"]);
    m.version    = readInt(o[u"version"]);
    m.updatedAt  = readDateTime(o[u"updated_at"]);
    return m;
}

}  // namespace aloha::models
