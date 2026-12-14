// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G44 — a post's event as an iCalendar file (RFC 5545): CRLF lines, text
// escaped, times in UTC, the post's address as URL and its state as STATUS,
// for whichever calendar app the system opens it with.

#include "aloha/models/Status.h"

#include <QString>

namespace aloha::ui {

/// Empty when the post announces no event.
[[nodiscard]] QString eventCalendar(const models::Status& status);

}  // namespace aloha::ui
