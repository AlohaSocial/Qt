// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §4 — the monogram and its colour, in one place. Three models grew their
// own copy of this, which is three chances for the same person to be drawn a
// different colour in the timeline, the thread and the notification list.

#include "aloha/models/Account.h"

namespace aloha::ui {

/// One or two letters from the best name available. Never empty: a row that
/// renders nothing where a face should be is a bug people report.
[[nodiscard]] QString avatarInitials(const models::Account&);

/// A stable hue per account, so the same person is the same colour every
/// time even before their avatar has loaded. Keyed on acct rather than id
/// because an id is per-server and the same person is the same person.
[[nodiscard]] int avatarHue(const models::Account&);

}  // namespace aloha::ui
