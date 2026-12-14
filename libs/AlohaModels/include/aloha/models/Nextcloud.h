// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The Nextcloud Social extensions. Every one is behind a capability flag and
// the app is fully usable with all of them off — 00 §2.

#include "aloha/models/Status.h"

namespace aloha::models {

/// 06 §6. Expiry is never longer than 24 h from insert and is enforced
/// client-side as well as by the server, because the promise of the feature is
/// that the thing goes away.
struct Story {
    QString id;
    Account account;
    QUrl    mediaUrl;
    std::optional<QUrl> previewUrl;
    QString caption;
    AttachmentKind kind = AttachmentKind::Image;
    int     durationSeconds = 5;
    bool    seen = false;
    /// Filled only on /stories/carousel and /stories/self: how many people
    /// watched is told to the poster and to nobody else.
    std::optional<int> viewCount;
    std::optional<QDateTime> createdAt;
    std::optional<QDateTime> expiresAt;

    static constexpr int kMaxLifetimeSeconds = 24 * 60 * 60;
    static constexpr int kMinDuration = 3;
    static constexpr int kMaxDuration = 30;

    [[nodiscard]] QDateTime effectiveExpiry() const;
    [[nodiscard]] bool isExpired(const QDateTime& now) const;

    static Decoded<Story> fromJson(const QJsonObject&);
};

struct StoryCarouselEntry {
    Account account;
    QList<Story> stories;
    [[nodiscard]] bool hasUnseen() const;
};

/// 06 §3. Per-reader, never federated, never shown to anyone else.
struct WatchPosition {
    QString statusId;
    double  position = 0.0;    // seconds
    double  duration = 0.0;
    std::optional<QDateTime> updatedAt;

    static constexpr double kMinReportableSeconds = 10.0;
    static constexpr double kForgetFraction       = 0.95;

    [[nodiscard]] double fraction() const;
    /// The server drops anything under 10 s watched or past 95 %; the client
    /// mirrors that rather than showing a row the server has forgotten.
    [[nodiscard]] bool isContinuable() const;

    static Decoded<WatchPosition> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct ContinueWatchingItem {
    Status        status;
    WatchPosition position;

    static Decoded<ContinueWatchingItem> fromJson(const QJsonObject&);
};

}  // namespace aloha::models
