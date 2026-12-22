// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Status.h"

namespace aloha::models {

/// What a moderator did to the reader's own account (Mastodon's
/// AccountWarning, under `moderation_warning`).
struct AccountWarning {
    QString id;
    /// "none", "disable", "mark_statuses_as_sensitive", "delete_statuses",
    /// "sensitive", "silence", "suspend".
    QString action;
    /// The moderator's own words, which may be empty.
    QString text;
    /// "approved", "rejected", "pending", or empty: not appealed.
    QString appealState;
};

/// Follows lost because a server or an account went away (Mastodon's
/// RelationshipSeveranceEvent, under `event`).
struct SeveranceEvent {
    /// "domain_block", "user_domain_block" or "account_suspension".
    QString type;
    QString targetName;
    int followersLost = 0;
    int followingLost = 0;
};

/// What an administrator is told about a new report (under `report`).
struct ReportNotice {
    QString id;
    QString comment;
    QString targetName;
};

/// One row of /api/v1/notifications (v1) or /api/v2/notifications (grouped).
/// 05 §7: groups render as one row; mentions, polls, edits and moderation
/// decisions never group.
struct Notification {
    QString id;               // v1 id, or v2 group_key
    bool    isGroup = false;
    NotificationKind kind = NotificationKind::Unknown;
    QString kindRaw;
    std::optional<QDateTime> createdAt;

    int groupCount = 1;
    QList<Account> sampleAccounts;   // v2: up to a handful; v1: exactly one
    std::optional<Status> status;
    /// The notifications about no post, where the server says more about
    /// them; Nextcloud Social names the kind only.
    std::optional<AccountWarning> warning;
    std::optional<SeveranceEvent> severance;
    std::optional<ReportNotice> report;
    /// `annual_report`: which year is ready, 0 when it is not said.
    int year = 0;
    /// G15, G68 — the id of the newest notification in the row (v1: its
    /// own id; v2: most_recent_notification_id), which is what the read
    /// marker is set to, and the oldest one on this page (v2: page_min_id),
    /// which is what the next page is asked for below.
    QString newestId;
    QString oldestId;

    [[nodiscard]] bool groupable() const;
    [[nodiscard]] const Account* primaryAccount() const;

    static Decoded<Notification> fromJson(const QJsonObject&);
    static Decoded<Notification> fromGroupedJson(const QJsonObject& group,
                                                 const QHash<QString, Account>& accounts,
                                                 const QHash<QString, Status>& statuses);
};

struct NotificationPolicy {
    QString forNotFollowing  = QStringLiteral("accept");
    QString forNotFollowers  = QStringLiteral("accept");
    QString forNewAccounts   = QStringLiteral("accept");
    QString forPrivateMentions = QStringLiteral("accept");
    QString forLimitedAccounts = QStringLiteral("accept");

    static Decoded<NotificationPolicy> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct NotificationRequest {
    QString id;
    Account account;
    int     notificationsCount = 0;
    std::optional<Status> lastStatus;

    static Decoded<NotificationRequest> fromJson(const QJsonObject&);
};

struct Marker {
    QString lastReadId;
    int     version = 0;
    std::optional<QDateTime> updatedAt;

    static Decoded<Marker> fromJson(const QJsonObject&);
};

}  // namespace aloha::models
