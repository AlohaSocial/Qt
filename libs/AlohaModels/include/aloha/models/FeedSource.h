// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 06 §2 — how each mode sources its content, and the client-side filtering
// rules for servers without the narrowing parameters. Pure decisions, in the
// model layer, so they are testable without a network.

#include "aloha/models/ContentClassifier.h"
#include "aloha/models/ServerCapabilities.h"

namespace aloha::models {

class FeedSource {
public:
    /// Over-fetching is capped: at most this many upstream pages per
    /// user-visible page, and the loop stops early if a page returns fewer
    /// than `limit` rows.
    static constexpr int kMaxUpstreamPages = 5;

    /// The multiplier applied to the requested page size when filtering
    /// client-side, from 06 §2's table.
    [[nodiscard]] static int overFetchFactor(FeedMode, const ServerCapabilities&);

    /// True when the server can narrow this mode itself, so no client-side
    /// filtering is needed.
    [[nodiscard]] static bool serverNarrows(FeedMode, const ServerCapabilities&);

    /// 06 §9 rule 3 — a mode with no server support is hidden, not broken.
    /// News has no client-side equivalent worth faking.
    [[nodiscard]] static bool isAvailable(FeedMode, const ServerCapabilities&);

    /// Does this status belong in this mode when filtering client-side?
    [[nodiscard]] static bool matches(FeedMode, const Status&);

    /// The cache key a mode pages against — 06 §1, each mode owns its own.
    [[nodiscard]] static QString timelineKey(FeedMode, const QString& source);

    /// 06 §2 — the mode's empty state says, once, that this server does not
    /// support media filtering and results may be sparse.
    [[nodiscard]] static bool resultsMayBeSparse(FeedMode, const ServerCapabilities&);
};

}  // namespace aloha::models
