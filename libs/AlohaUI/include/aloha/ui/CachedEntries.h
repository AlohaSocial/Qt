// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/TimelineModel.h"

#include <optional>

namespace aloha::ui {

/// The cached rows as entries for a list that shows some of them already.
/// With `changed`, only posts the list does not have, and those named (or
/// boosting or quoting one named), are read and parsed: one streamed post
/// costs one post, however long the list. Without it, everything is read.
[[nodiscard]] QList<TimelineModel::Entry> cachedEntries(
    store::TimelineRepository&, const QString& accountId, const TimelineModel&,
    const QList<store::TimelineRow>& rows, const std::optional<QSet<QString>>& changed);

/// The posts a page brought or refreshed, for `changed` above.
[[nodiscard]] QSet<QString> idsIn(const QList<models::Status>& page);

}  // namespace aloha::ui
