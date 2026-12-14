// SPDX-License-Identifier: MIT
#pragma once

#include "aloha/models/Enums.h"
#include "aloha/models/Instance.h"

#include <QHash>

namespace aloha::models {

/// 02 §3. Computed once per account at sign-in, refreshed on launch and every
/// 24 h, persisted. Never inferred from a hostname.
///
/// The governing rule: a capability that cannot be determined is treated as
/// absent, and the app must be fully usable with every flag false.
struct ServerCapabilities {
    QUrl    apiBase;
    QString softwareName;      // nodeinfo: "nextcloud social", "mastodon", …
    QString softwareVersion;
    std::optional<int> mastodonApiVersion;

    // Transport
    std::optional<QUrl>    streamingUrl;
    std::optional<QString> webPushVapidKey;   // read, never used; see 08 §6

    // Mastodon 4.x surfaces
    bool groupedNotifications = false;
    bool notificationPolicy   = false;
    bool filtersV2            = false;
    bool editHistory          = false;
    bool translation          = false;
    QHash<QString, QStringList> translationLanguages;

    // Nextcloud Social extensions
    bool onlyMediaFilter = false;
    bool onlyVideoFilter = false;
    bool onlyNewsFilter  = false;
    bool hlsLadder       = false;   // latched on first hls_url sighting
    bool watchPositions  = false;
    bool stories         = false;
    bool collections     = false;
    bool emojiReactions  = false;
    bool quotePosts      = false;
    bool mediaFromNextcloudFiles = false;
    bool preferencesWrite = false;

    ServerLimits limits;

    /// Aloha wellbeing SPEC — `configuration.wellbeing.break_reminder_minutes`.
    /// Per account, because it is the account's server that decides. 0 = off.
    int breakReminderMinutes = kDefaultBreakReminderMinutes;

    // Desktop-only, not from the Mastodon surface. 03 §8.
    bool nextcloudConnected = false;

    [[nodiscard]] bool isNextcloudSocial() const;
    /// 06 §2 — News has no client-side equivalent worth faking, so the mode is
    /// hidden rather than emptied where the server cannot narrow to it.
    [[nodiscard]] bool supportsMode(FeedMode) const;

    static ServerCapabilities fromInstance(const Instance&, const QUrl& apiBase);
    [[nodiscard]] QJsonObject toJson() const;
    static ServerCapabilities fromJson(const QJsonObject&);
};

}  // namespace aloha::models
