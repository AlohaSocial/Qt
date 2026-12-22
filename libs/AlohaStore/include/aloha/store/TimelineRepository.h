// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §3 — the only thing that issues SQL for timelines. Views never do.
//
// The gap rule is the single most important correctness rule in the cache:
// never silently join two disjoint ranges. That produces a timeline with
// invisible holes, which is the most common bug in clients of this kind.

#include "aloha/store/Database.h"

#include "aloha/models/Status.h"

#include <QHash>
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
    /// The ids that were not in the timeline before, newest first — what
    /// a new-posts pill counts (G14).
    QStringList insertedIds;
    /// The rows that left it: posts the server no longer lists inside the
    /// page's range, and markers of gaps the page closed.
    QStringList removedIds;
};

/// G14 — one entry as a list draws it: a post, or a "Load the posts in
/// between" row standing where the cache has a hole.
struct TimelineEntry {
    /// Non-empty for a gap row: the marker's own id.
    QString gapId;
    models::Status status;
    [[nodiscard]] bool isGap() const { return !gapId.isEmpty(); }
};

/// The posts either side of a gap: the next page is asked for below
/// `above` (max_id) and down to `below` (since_id).
struct GapBounds {
    QString above;
    QString below;
};

struct GapFill {
    int inserted = 0;
    /// The hole is gone: the page was short, or it reached a post already
    /// cached below it. Otherwise the marker moved down under the page.
    bool closed = false;
    QStringList touchedIds;
};

class TimelineRepository : public QObject {
    Q_OBJECT

public:
    explicit TimelineRepository(Database&, QObject* parent = nullptr);

    /// Works a page (newest first, as the server sends it) into a timeline.
    ///
    /// Home, the public timelines and the modes are ordered by id on the
    /// server, and so is the cache: a page is placed where its ids belong,
    /// whatever was cached or streamed meanwhile. Within the page's range the
    /// server's word is final — a cached post it no longer lists there is
    /// gone. "For you" and a profile come in the server's own order; their
    /// first page replaces the list.
    ///
    /// `atHead` is a refresh rather than paging backwards. `pageWasFull` says
    /// there may be more below the page.
    ///
    /// The gap rule (04 §3, 08 §8 rule 2): where nothing proves that the
    /// page's lowest post and the cached one below it are neighbours, a gap
    /// marker goes between rather than joining the two. `anchored` says the
    /// page was asked for with min_id = the newest cached post, which makes
    /// it contiguous with the cache by construction: no gap. `meetsStream`
    /// says the stream was up when the page was asked for, so whatever was
    /// streamed above it follows on it.
    MergeResult merge(const QString& accountId, const QString& timelineKey,
                      const QList<models::Status>& page, bool atHead,
                      bool pageWasFull, bool anchored = false,
                      bool meetsStream = false);
    /// One post from the stream. `continuous` says the stream has been up
    /// since the last page from the top was fetched, so nothing can be
    /// missing below the post; otherwise a gap marker goes under it.
    MergeResult mergeStreamed(const QString& accountId, const QString& timelineKey,
                              const models::Status& status, bool continuous);

    /// G14 — the timeline as a list draws it, gap rows included, newest
    /// first.
    [[nodiscard]] QList<TimelineEntry> entries(const QString& accountId,
                                               const QString& timelineKey,
                                               int limit = 200);
    /// The cached posts directly above and below a gap marker.
    [[nodiscard]] std::optional<GapBounds> gapBounds(const QString& accountId,
                                                     const QString& timelineKey,
                                                     const QString& gapId);
    /// Writes a page fetched for a gap (max_id = the post above it) into
    /// the hole, newest first, under the post above. A short page, or one
    /// that reaches a post already cached below, closes the gap; otherwise
    /// the marker moves down under the page, where the hole now is.
    GapFill fillGap(const QString& accountId, const QString& timelineKey,
                    const QString& gapId, const QList<models::Status>& page,
                    bool pageWasFull);

    /// G15 — the read marker as last known on this computer, so the
    /// "caught up" line can be drawn before the server answers.
    [[nodiscard]] QString marker(const QString& accountId, const QString& timeline);
    void setMarker(const QString& accountId, const QString& timeline,
                   const QString& lastReadId);

    /// G65 — 08 §5: a notification is raised at most once. What was raised
    /// (or deliberately not: read, switched off, on screen) is kept in the
    /// notification table, keyed by its server id (v2: the group key), with
    /// the group's size then, so a group that grows is raised again in place.
    struct RaisedNotification {
        QString id;
        QString kind;
        QDateTime createdAt;
        int groupCount = 1;
    };
    [[nodiscard]] QHash<QString, int> raisedNotifications(const QString& accountId);
    /// Marks them raised_locally. Rows older than 30 days are dropped at the
    /// same time: they can no longer come back in a first page.
    void markNotificationsRaised(const QString& accountId,
                                 const QList<RaisedNotification>&);

    [[nodiscard]] QList<TimelineRow> rows(const QString& accountId,
                                          const QString& timelineKey,
                                          int limit = 200);
    [[nodiscard]] std::optional<models::Status> status(const QString& accountId,
                                                       const QString& serverId);
    /// Several posts at once, with what they boost and quote, in a fixed
    /// number of reads.
    [[nodiscard]] QHash<QString, models::Status> statusesById(const QString& accountId,
                                                              const QStringList& ids);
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
    int removeWhere(const QString& accountId, const QString& condition, const QString& value);
    struct Slot;
    struct Placement {
        bool atHead = false;
        bool mayHaveMore = false;
        bool joined = false;
        bool joinedAbove = false;
        QString fillsGap = {};
        bool wholeList = false;
    };
    MergeResult place(const QString& accountId, const QString& timelineKey,
                      const QList<models::Status>& page, const Placement&);
    [[nodiscard]] bool readSlots(QSqlDatabase&, const QString& accountId, const QString& key,
                                 const QString& downTo, QList<Slot>* out);
    enum class Stored { Yes, No, NoRoom };
    [[nodiscard]] Stored store(QSqlDatabase&, const QString& accountId,
                               const QString& timelineKey, const QStringList& dropped,
                               QList<Slot> rows, bool partly);

    Database& db_;
};

}  // namespace aloha::store
