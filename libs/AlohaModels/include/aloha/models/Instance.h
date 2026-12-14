// SPDX-License-Identifier: MIT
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

/// The break reminder's limit when a server does not publish one — a plain
/// Mastodon, or a Nextcloud Social from before the key existed. The shared
/// contract (Aloha wellbeing SPEC) fixes it at 30 minutes on every client.
inline constexpr int kDefaultBreakReminderMinutes = 30;

/// `configuration.wellbeing.break_reminder_minutes`, published by Aloha
/// Social in both /api/v1/instance and /api/v2/instance. Absent (or not a
/// number) means the default; 0 or negative means the administrator turned
/// the reminder off, and is normalised to 0.
[[nodiscard]] int readBreakReminderMinutes(const QJsonObject& instance);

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
    /// Minutes of continuous use before the break reminder; 0 = off.
    int breakReminderMinutes = kDefaultBreakReminderMinutes;
    QList<InstanceRule> rules;
    ServerLimits limits;
    std::optional<Account> contactAccount;

    static Decoded<Instance> fromJsonV2(const QJsonObject&);
    static Decoded<Instance> fromJsonV1(const QJsonObject&);
};

}  // namespace aloha::models
