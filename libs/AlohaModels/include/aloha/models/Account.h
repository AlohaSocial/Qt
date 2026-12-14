// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Json.h"

#include <QList>

namespace aloha::models {

struct CustomEmoji {
    QString shortcode;
    QUrl    url;
    QUrl    staticUrl;
    bool    visibleInPicker = true;
    QString category;

    static Decoded<CustomEmoji> fromJson(const QJsonObject&);
};

struct AccountField {
    QString name;
    QString value;                       // HTML
    std::optional<QDateTime> verifiedAt;

    [[nodiscard]] bool isVerified() const { return verifiedAt.has_value(); }

    static Decoded<AccountField> fromJson(const QJsonObject&);
};

struct Account {
    QString id;
    QString username;
    QString acct;                        // alice, or alice@remote.example
    QString displayName;
    QString note;                        // HTML
    QUrl    url;

    // 04 §2 rule 2: Nextcloud Social can send "" for avatar, because
    // Person::exportAsLocal() falls through to a possibly-empty stored value.
    // Empty means "no image", never a decode failure for the whole account.
    std::optional<QUrl> avatar;
    std::optional<QUrl> avatarStatic;
    std::optional<QUrl> header;
    std::optional<QUrl> headerStatic;

    bool locked       = false;
    bool bot          = false;
    /// G94 — `role.permissions` of the signed-in account (verify_credentials
    /// only): Mastodon's bitmask, sent as a string. 0 elsewhere.
    qint64 rolePermissions = 0;
    bool discoverable = false;
    bool group        = false;
    bool suspended    = false;
    bool limited      = false;

    std::optional<QDateTime> createdAt;
    std::optional<QDateTime> lastStatusAt;

    int followersCount = 0;
    int followingCount = 0;
    int statusesCount  = 0;

    QList<AccountField> fields;
    QList<CustomEmoji>  emojis;

    /// "alice@host", built from acct plus the instance host when acct is local.
    [[nodiscard]] QString handleWithHost(const QString& localHost) const;
    /// The host part of acct, or localHost when the account is local.
    [[nodiscard]] QString host(const QString& localHost) const;
    [[nodiscard]] bool    isRemote() const { return acct.contains(u'@'); }
    /// displayName, falling back to username — a display name may legitimately
    /// be empty and a row that then renders nothing is a bug people report.
    [[nodiscard]] QString bestName() const;

    static Decoded<Account> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

}  // namespace aloha::models
