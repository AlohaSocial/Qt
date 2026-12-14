// SPDX-License-Identifier: MIT
#pragma once

// 04 §3 — the only thing that issues SQL for timelines. Views never do.
//
// The gap rule is the single most important correctness rule in the cache:
// never silently join two disjoint ranges. That produces a timeline with
// invisible holes, which is the most common bug in clients of this kind.

#include "aloha/store/Database.h"

#include "aloha/models/Status.h"

#include <QObject>

namespace aloha::store {

/// An entry as the timeline renders it: either a status or a "Load more" row.
struct TimelineRow {
    QString statusId;
    bool    isGapMarker = false;
    qint64  position = 0;
};

struct MergeResult {
    int inserted = 0;
    int updated  = 0;
    bool gapInserted = false;
};

class TimelineRepository : public QObject {
    Q_OBJECT

public:
    explicit TimelineRepository(Database&, QObject* parent = nullptr);

    /// Writes the statuses and their timeline entries. `atHead` means the page
    /// came from a refresh (min_id or a cold load) rather than from paging
    /// backwards, which is what decides whether a gap can appear.
    ///
    /// `pageWasFull` is items.size() == limit. A full page from a min_id fetch
    /// means there may be more — 08 §8 rule 2.
    MergeResult merge(const QString& accountId, const QString& timelineKey,
                      const QList<models::Status>& page, bool atHead,
                      bool pageWasFull);

    [[nodiscard]] QList<TimelineRow> rows(const QString& accountId,
                                          const QString& timelineKey,
                                          int limit = 200);
    [[nodiscard]] std::optional<models::Status> status(const QString& accountId,
                                                       const QString& serverId);
    [[nodiscard]] QList<models::Status> statuses(const QString& accountId,
                                                 const QString& timelineKey,
                                                 int limit = 200);

    /// The newest and oldest cached ids, which are the anchors every fetch
    /// uses — 08 §8 rule 1.
    [[nodiscard]] QString newestId(const QString& accountId, const QString& key);
    [[nodiscard]] QString oldestId(const QString& accountId, const QString& key);

    /// Closes a gap once the rows either side have been joined.
    bool clearGap(const QString& accountId, const QString& key,
                  const QString& atStatusId);
    [[nodiscard]] bool hasGap(const QString& accountId, const QString& key);

    /// 08 §8 rule 3 — a deletion removes the status and every entry pointing
    /// at it, in every timeline.
    int removeStatus(const QString& accountId, const QString& serverId);
    /// 11 §1 — after a block or a mute, everything the account wrote leaves
    /// the cache at once, with the boosts of it, rather than waiting for a
    /// refresh to stop showing it. Returns the timeline entries removed.
    int removeStatusesByAuthor(const QString& accountId, const QString& authorId);

    /// Optimistic local action, reconciled against the server's response.
    bool setInteraction(const QString& accountId, const QString& serverId,
                        const QString& column, bool value, int countDelta);

    /// Writes a fresher copy of one status — a poll after voting — without
    /// touching any timeline's entries or positions.
    bool updateStatus(const QString& accountId, const models::Status&);

    [[nodiscard]] int count(const QString& accountId, const QString& timelineKey);

Q_SIGNALS:
    void timelineChanged(const QString& accountId, const QString& timelineKey);

private:
    [[nodiscard]] bool writeStatus(QSqlDatabase&, const QString& accountId,
                                   const models::Status&);
    [[nodiscard]] std::optional<models::Status> readStatus(const QString& accountId,
                                                           const QString& serverId,
                                                           int depth);
    [[nodiscard]] qint64 nextPosition(QSqlDatabase&, const QString& accountId,
                                      const QString& key, bool atHead);

    Database& db_;
};

}  // namespace aloha::store
