// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Status.h"

namespace aloha::models {

/// 06 §4 — the short/photo/video/audio/news decision. A pure function, in one
/// place, with a fixture corpus. It is the single place the rule lives.
class ContentClassifier {
public:
    struct Result {
        ContentKind kind = ContentKind::Text;
        /// True when meta was missing and the decision could not be made.
        /// The status is provisionally excluded from Shorts and reclassified
        /// once the player reports dimensions and duration — 06 §4.
        bool deferred = false;
        std::optional<double> primaryAspect;
        std::optional<double> primaryDuration;
    };

    /// The thresholds are the contract, not implementation detail.
    static constexpr double kMaxShortDuration      = 180.0;  // seconds
    static constexpr double kMaxShortAspect        = 1.0;    // portrait or square
    static constexpr double kShortDurationOverride = 60.0;   // promotes any aspect

    [[nodiscard]] static Result classify(const Status& status);

    /// Re-run once the player has reported real dimensions, for a status whose
    /// first classification was deferred. Persisted so it costs nothing twice.
    [[nodiscard]] static ContentKind reclassify(const Status& status,
                                                double width, double height,
                                                double duration);

    [[nodiscard]] static bool hasShortTag(const Status& status);
};

}  // namespace aloha::models
