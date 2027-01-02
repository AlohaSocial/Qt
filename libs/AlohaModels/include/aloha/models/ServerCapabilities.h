// SPDX-License-Identifier: GPL-3.0-or-later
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
    bool onlyShortFilter = false;  // explicit /api/v2/config feature + limits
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

    /// G12 — who may read the Local and Global timelines (Mastodon 4.4
    /// `timelines_access.live_feeds`). Empty means the server did not say,
    /// which is "public".
    QString localFeedAccess;
    QString remoteFeedAccess;

    // Desktop-only, not from the Mastodon surface. 03 §8.
    bool nextcloudConnected = false;

    [[nodiscard]] bool isNextcloudSocial() const;
    /// 06 §2 — News has no client-side equivalent worth faking, so the mode is
    /// hidden rather than emptied where the server cannot narrow to it.
    [[nodiscard]] bool supportsMode(FeedMode) const;
    /// G12 — whether a timeline source can be read: "home" needs a sign-in;
    /// "local" and "federated" are offered unless the server switched them
    /// off, or restricted them to signed-in readers and nobody is.
    [[nodiscard]] bool feedSourceAvailable(const QString& source, bool signedIn) const;

    /// Aloha advertises its server-side short rule explicitly in /api/v2/config.
    [[nodiscard]] static bool advertisesShortFilter(const QJsonObject& config);
    static ServerCapabilities fromInstance(const Instance&, const QUrl& apiBase);
    [[nodiscard]] QJsonObject toJson() const;
    static ServerCapabilities fromJson(const QJsonObject&);
};

}  // namespace aloha::models
