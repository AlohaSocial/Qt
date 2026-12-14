// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// GET /api/v1/preferences — the signed-in person's own server-side
// preferences. Only the keys something in the app reads are decoded; the
// rest of the document is Mastodon's and joins here when it is used.

#include "aloha/models/Json.h"

#include <optional>

namespace aloha::models {

struct Preferences {
    /// Aloha Social's `wellbeing:break_reminder_minutes`: the person's own
    /// break-reminder length, 0 = off. Absent on every other server, which
    /// is how the app knows to keep the choice on the device instead —
    /// so absent stays absent here rather than becoming a default. 02 §8.
    std::optional<int> breakReminderMinutes;

    static Preferences fromJson(const QJsonObject&);
};

/// The `{"minutes": N}` answer of GET and PATCH /api/v1/social/break_reminder.
/// Empty when the body is not that shape. Negative is normalised to 0 (off).
[[nodiscard]] std::optional<int> readBreakReminderAnswer(const QJsonObject&);

}  // namespace aloha::models
