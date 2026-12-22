// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G65 — which notifications become desktop notifications, decided in one
// pure function so every rule in 08 §5 is a test, not a hope:
//
//  - Nothing before the server's read marker is known, and nothing at or
//    below it: what was read on another device is not news (Android).
//  - Raised at most once per id (v2: per group key); a group that grew is
//    raised again under the same key, which replaces it in place.
//  - Nothing older than this computer's sign-in, and nothing older than
//    12 hours: the backlog of a first sign-in or a long night is not a
//    burst of banners (Apple).
//  - Switched off (all, or the kind) and on screen (Activities, or the
//    post's own thread, in the focused window) are settled silently: they
//    count as raised and never come back.
//  - Quiet hours and a pause hold: nothing is raised and nothing is
//    settled, so what is still unread when they end is raised then.
//  - A post one of the person's filters hides raises nothing; one a filter
//    warns about shows the filter's name instead of its words.
//  - More than a handful at once become one summary.
//  - Kept for a digest, or for the hour's bundle, where the person chose so
//    (NotificationDelivery); mentions never are.

#include "aloha/models/Notification.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/ui/NotificationDelivery.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QTime>

#include <utility>

namespace aloha::ui {

struct NotifierInput {
    /// The first page, newest first.
    QList<models::Notification> page;
    /// The notifications read marker; `markerKnown` false until the
    /// server's has been read (or found missing).
    QString readMarker;
    bool markerKnown = false;
    /// Already settled: id → group size when raised.
    QHash<QString, int> raised;
    QDateTime accountAddedAt;
    QDateTime now;

    bool enabled = true;
    /// The kinds switched on (SettingsController::notificationKindKeys).
    QStringList kinds;
    bool quiet = false;
    bool paused = false;

    /// The focused window shows Activities, or this post's thread.
    bool activitiesOnScreen = false;
    QString threadOnScreen;

    /// The person's keyword filters, beside the server's own verdicts.
    QList<models::FilterV2> filters;
    /// "Show the numbers".
    bool showCounts = true;

    /// The account's handle, shown when more than one is signed in.
    QString subtitle;
    int maxSeparate = 4;
    DeliveryPlan delivery;
};

struct NotifierDecision {
    QList<platform::DesktopNotification> post;
    /// Settled now, raised or not.
    QList<models::Notification> settled;
    /// Waiting for quiet hours or a pause to end, for the digest or for the
    /// hour's bundle.
    int held = 0;
    /// Those the plan keeps, for the next time this is asked: a digest is
    /// longer than one page.
    QList<models::Notification> waiting;
    /// When the first of them is due; not set while nothing waits.
    QDateTime nextDue;
    bool digestDelivered = false;
    bool bundleDelivered = false;
};

class DesktopNotifier {
public:
    [[nodiscard]] static NotifierDecision decide(const NotifierInput&);

    /// Which Settings kind a notification belongs to.
    [[nodiscard]] static QString kindOf(const models::Notification&);
    /// Whether `now` falls in [from, to) — whole hours, wrapping midnight.
    /// from == to is never quiet.
    [[nodiscard]] static bool inQuietHours(int fromHour, int toHour, const QTime& now);
    /// One notification as the system shows it.
    [[nodiscard]] static platform::DesktopNotification present(
        const models::Notification&, const QString& subtitle,
        const QList<models::FilterV2>& filters = {}, bool showCounts = true);
    /// Where a click goes: "status:<id>", "profile:<id>" or "activities".
    [[nodiscard]] static QString targetOf(const models::Notification&);
    /// The same with the account it came for: a click may come hours later,
    /// when another account is showing, whose ids mean other posts.
    [[nodiscard]] static QString forAccount(const QString& accountId, const QString& target);
    /// The two parts again; no account for a target without one.
    [[nodiscard]] static std::pair<QString, QString> accountAndTarget(const QString& target);
    /// The summary that stands for several.
    [[nodiscard]] static platform::DesktopNotification summary(
        const QList<models::Notification>&, const QString& subtitle, bool showCounts = true);
    static constexpr int kStaleHours = 12;
    /// With a digest once a day, a day-old like is on time.
    static constexpr int kStaleDigestHours = 48;
};

}  // namespace aloha::ui
