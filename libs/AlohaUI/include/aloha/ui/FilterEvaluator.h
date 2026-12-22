// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G78 — what the person's filters say about one post, in one place: the
// timelines, Activities, the tray and desktop notifications all ask here, so
// a post a filter hides from the feed is not read out by a banner instead.

#include "aloha/models/Filter.h"
#include "aloha/models/Status.h"

namespace aloha::ui {

struct FilterVerdict {
    /// "hide", "warn", or empty: nothing matched.
    QString action;
    /// The filter that decided.
    QString title;

    [[nodiscard]] bool hides() const { return action == QLatin1String("hide"); }
    [[nodiscard]] bool warns() const { return action == QLatin1String("warn"); }
};

/// The filters applied to the post as it is read: its words without markup,
/// its content warning, its id. Hiding outranks warning.
[[nodiscard]] FilterVerdict filterVerdict(const QList<models::FilterV2>& filters,
                                          models::FilterContext context,
                                          const models::Status& status);
/// The server's own verdict, sent with the post (`filtered`): it covers a
/// filter this app has not read yet.
[[nodiscard]] FilterVerdict serverFilterVerdict(models::FilterContext context,
                                                const models::Status& status);
/// Both, for a post just received.
[[nodiscard]] FilterVerdict notificationVerdict(const QList<models::FilterV2>& filters,
                                                const models::Status& status);
/// The one line shown for a post outside the timelines: the filter's name
/// where one warns, else the content warning, else its words.
[[nodiscard]] QString previewText(const models::Status& status, const FilterVerdict& verdict);

}  // namespace aloha::ui
