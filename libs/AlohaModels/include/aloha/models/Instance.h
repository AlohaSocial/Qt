// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Account.h"

namespace aloha::models {

/// 02 §2 — read at runtime, never hardcoded. The defaults here are Mastodon's
/// documented ones, used only when a server omits the field.
struct ServerLimits {
    int maxCharacters            = 500;
    int charactersReservedPerUrl = 23;
    int maxMediaAttachments      = 4;
    qint64 imageSizeLimit        = 10LL * 1024 * 1024;
    qint64 videoSizeLimit        = 40LL * 1024 * 1024;
    int maxPollOptions           = 4;
    int maxPollCharactersPerOption = 50;
    int minPollExpiration        = 300;
    int maxPollExpiration        = 2629746;
    QStringList supportedMimeTypes;

    static ServerLimits fromInstanceJson(const QJsonObject& instance);
    [[nodiscard]] QJsonObject toJson() const;
    static ServerLimits fromJson(const QJsonObject&);
};

struct InstanceRule {
    QString id;
    QString text;
    QString hint;
};

struct Instance {
    QString domain;
    QString title;
    QString description;
    QString shortDescription;
    QString version;
    QString sourceUrl;
    std::optional<QUrl> thumbnail;
    int  userCount   = 0;
    int  statusCount = 0;
    bool registrationsEnabled = false;
    bool approvalRequired     = false;
    /// Where an account is created, in a browser. Empty when the server
    /// takes nobody or does not say.
    QUrl registrationUrl;
    QString contactEmail;

    /// 08 §1 — an empty urls object is Nextcloud Social saying "do not wait
    /// for a socket". Absent here means exactly that.
    std::optional<QUrl> streamingApi;
    /// An empty vapid_key is the server saying "do not offer push".
    std::optional<QString> vapidKey;

    bool translationEnabled = false;
    /// G12 — Mastodon 4.4's `configuration.timelines_access.live_feeds`:
    /// "public", "authenticated" or "disabled". Empty when the server does
    /// not say, which every older server and Nextcloud Social mean as
    /// "public".
    QString localFeedAccess;
    QString remoteFeedAccess;
    QList<InstanceRule> rules;
    ServerLimits limits;
    std::optional<Account> contactAccount;

    static Decoded<Instance> fromJsonV2(const QJsonObject&);
    static Decoded<Instance> fromJsonV1(const QJsonObject&);
};

}  // namespace aloha::models
