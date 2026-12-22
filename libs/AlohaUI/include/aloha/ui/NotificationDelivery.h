// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §5, §8 — when a desktop notification is shown: as it arrives, bundled
// (likes, boosts and follows, one notification an hour) or in a digest at up
// to four hours of the day. Somebody talking to the person is never kept
// back. Pure functions; DesktopNotifier::decide asks them.

#include "aloha/models/Notification.h"
#include "aloha/platform/NotificationService.h"

#include <QDateTime>
#include <QList>

namespace aloha::ui {

/// What the person chose, and when each was last delivered.
struct DeliveryPlan {
    bool digest = false;
    /// Whole hours, 0–23, local time.
    QList<int> digestHours{8};
    /// Likes, boosts and follows at most once an hour. The digest has them
    /// anyway.
    bool hourly = false;
    QDateTime lastDigest;
    QDateTime lastBundle;
};

/// One activity that waited, and how many of its group are news (a group of
/// five likes raised before with three brings two).
struct WaitingActivity {
    models::Notification notification;
    int news = 1;
};

class NotificationDelivery {
public:
    enum class When { Now, Digest, Bundle };

    [[nodiscard]] static When whenFor(const DeliveryPlan&, const models::Notification&);
    /// Whether a digest hour has passed since the last digest. A plan that
    /// never delivered one is not due: it starts with the next hour.
    [[nodiscard]] static bool digestDue(const DeliveryPlan&, const QDateTime& now);
    [[nodiscard]] static bool bundleDue(const DeliveryPlan&, const QDateTime& now);
    [[nodiscard]] static QDateTime nextDigest(const DeliveryPlan&, const QDateTime& now);
    /// Everything that waited, in one: "12 notifications", "8 likes · 4 boosts".
    [[nodiscard]] static platform::DesktopNotification summary(
        const QList<WaitingActivity>&, const QString& keyPrefix, const QString& subtitle,
        bool showCounts);

    static constexpr int kMaxDigestHours = 4;
    static constexpr int kBundleSeconds = 3600;
};

}  // namespace aloha::ui
