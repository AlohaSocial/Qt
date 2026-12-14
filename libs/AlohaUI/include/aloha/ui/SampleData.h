// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Fixture-backed content for running the shell before the network layer is
// wired up. It goes through the real decoder, so what the window renders is
// what a server response would produce — 12 §2's corpus, not a mock model.

#include "aloha/models/Status.h"

namespace aloha::ui {

[[nodiscard]] QList<models::Status> sampleTimeline();

}  // namespace aloha::ui
