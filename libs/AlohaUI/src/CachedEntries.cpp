// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/CachedEntries.h"

namespace aloha::ui {

QList<TimelineModel::Entry> cachedEntries(store::TimelineRepository& repo,
                                          const QString& accountId, const TimelineModel& model,
                                          const QList<store::TimelineRow>& rows,
                                          const std::optional<QSet<QString>>& changed)
{
    const QSet<QString> known = changed ? model.knownEntries(*changed) : QSet<QString>{};
    QStringList wanted;
    for (const store::TimelineRow& row : rows) {
        if (!row.isGapMarker && !known.contains(row.statusId)) {
            wanted.append(row.statusId);
        }
    }
    const QHash<QString, models::Status> read = repo.statusesById(accountId, wanted);

    QList<TimelineModel::Entry> entries;
    entries.reserve(rows.size());
    for (const store::TimelineRow& row : rows) {
        if (row.isGapMarker) {
            entries.append({.gapId = row.statusId});
        } else if (known.contains(row.statusId)) {
            entries.append({.keep = row.statusId});
        } else if (const auto it = read.constFind(row.statusId); it != read.cend()) {
            entries.append({.status = *it});
        }
    }
    return entries;
}

QSet<QString> idsIn(const QList<models::Status>& page)
{
    QSet<QString> ids;
    for (const models::Status& s : page) {
        ids.insert(s.id);
        ids.insert(s.displayed().id);
        if (s.displayed().quoteOfId) {
            ids.insert(*s.displayed().quoteOfId);
        }
    }
    return ids;
}

}  // namespace aloha::ui
