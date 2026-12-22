// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/store/TimelineRepository.h"

#include "aloha/html/Parser.h"
#include "aloha/models/ContentClassifier.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSqlError>
#include <QTimeZone>
#include <QSqlQuery>

namespace aloha::store {
namespace {

QString encode(const QJsonObject& o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString encodeArray(const QJsonArray& a)
{
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}


qint64 toSecs(const std::optional<QDateTime>& dt)
{
    return dt ? dt->toSecsSinceEpoch() : 0;
}

}  // namespace

TimelineRepository::TimelineRepository(Database& db, QObject* parent)
    : QObject(parent), db_(db)
{
}

bool TimelineRepository::writeStatus(QSqlDatabase& db, const QString& accountId,
                                     const models::Status& s)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT INTO status (account_id, server_id, uri, url, created_at, "
        " edited_at, content, plain_text, spoiler_text, visibility, sensitive, "
        " language, replies_count, reblogs_count, favourites_count, favourited, "
        " reblogged, bookmarked, pinned, muted, in_reply_to_id, reblog_of_id, "
        " quote_of_id, author_json, attachments_json, tags_json, mentions_json, "
        " emojis_json, card_json, poll_json, content_kind, primary_media_aspect, "
        " primary_media_duration, cached_at, in_reply_to_account_id, "
        " reactions_json, event_json, application_json, quote_state, dislikes_count) "
        "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account_id, server_id) DO UPDATE SET "
        " uri=excluded.uri, url=excluded.url, created_at=excluded.created_at, "
        " visibility=excluded.visibility, language=excluded.language, "
        " in_reply_to_id=excluded.in_reply_to_id, "
        " in_reply_to_account_id=excluded.in_reply_to_account_id, "
        " reblog_of_id=excluded.reblog_of_id, quote_of_id=excluded.quote_of_id, "
        " author_json=excluded.author_json, tags_json=excluded.tags_json, "
        " content_kind=excluded.content_kind, "
        " primary_media_aspect=excluded.primary_media_aspect, "
        " primary_media_duration=excluded.primary_media_duration, "
        " reactions_json=excluded.reactions_json, event_json=excluded.event_json, "
        " quote_state=excluded.quote_state, dislikes_count=excluded.dislikes_count, "
        // The app a post was written with comes with the opened post only.
        " application_json=COALESCE(excluded.application_json, application_json), "
        " content=excluded.content, plain_text=excluded.plain_text, "
        " edited_at=excluded.edited_at, replies_count=excluded.replies_count, "
        " reblogs_count=excluded.reblogs_count, "
        " favourites_count=excluded.favourites_count, "
        " favourited=excluded.favourited, reblogged=excluded.reblogged, "
        " bookmarked=excluded.bookmarked, pinned=excluded.pinned, "
        " muted=excluded.muted, spoiler_text=excluded.spoiler_text, "
        " sensitive=excluded.sensitive, attachments_json=excluded.attachments_json, "
        " mentions_json=excluded.mentions_json, emojis_json=excluded.emojis_json, "
        " poll_json=excluded.poll_json, card_json=excluded.card_json, "
        " cached_at=excluded.cached_at"));

    // 04 §1 — the plain-text projection is derived here, at write time.
    // Deriving it anywhere else would mean two parsers that can disagree.
    const QString plain = html::Parser::parseStatus(s).plain;
    const auto classified = models::ContentClassifier::classify(s);

    QJsonArray attachments;
    for (const models::MediaAttachment& a : s.attachments) {
        attachments.append(a.toJson());
    }
    QJsonArray tags;
    for (const models::Tag& t : s.tags) {
        tags.append(QJsonObject{{QStringLiteral("name"), t.name},
                                {QStringLiteral("url"), t.url.toString()}});
    }
    QJsonArray mentions;
    for (const models::Mention& m : s.mentions) {
        mentions.append(QJsonObject{{QStringLiteral("id"), m.id},
                                    {QStringLiteral("acct"), m.acct},
                                    {QStringLiteral("username"), m.username},
                                    {QStringLiteral("url"), m.url.toString()}});
    }
    QJsonArray emojis;
    for (const models::CustomEmoji& e : s.emojis) {
        emojis.append(QJsonObject{{QStringLiteral("shortcode"), e.shortcode},
                                  {QStringLiteral("url"), e.url.toString()},
                                  {QStringLiteral("static_url"), e.staticUrl.toString()}});
    }

    q.addBindValue(accountId);
    q.addBindValue(s.id);
    q.addBindValue(notNull(s.uri));
    q.addBindValue(s.url ? s.url->toString() : QString());
    q.addBindValue(toSecs(s.createdAt));
    q.addBindValue(s.editedAt ? QVariant(toSecs(s.editedAt)) : QVariant());
    q.addBindValue(notNull(s.content));
    q.addBindValue(notNull(plain));
    q.addBindValue(notNull(s.spoilerText));
    q.addBindValue(notNull(s.visibilityRaw));
    q.addBindValue(s.sensitive);
    q.addBindValue(s.language);
    q.addBindValue(s.repliesCount);
    q.addBindValue(s.reblogsCount);
    q.addBindValue(s.favouritesCount);
    q.addBindValue(s.favourited);
    q.addBindValue(s.reblogged);
    q.addBindValue(s.bookmarked);
    q.addBindValue(s.pinned);
    q.addBindValue(s.muted);
    q.addBindValue(s.inReplyToId ? QVariant(*s.inReplyToId) : QVariant());
    q.addBindValue(s.reblog ? QVariant(s.reblog->id) : QVariant());
    q.addBindValue(s.quoteOfId ? QVariant(*s.quoteOfId) : QVariant());
    q.addBindValue(notNull(encode(s.account.toJson())));
    q.addBindValue(encodeArray(attachments));
    q.addBindValue(encodeArray(tags));
    q.addBindValue(encodeArray(mentions));
    q.addBindValue(encodeArray(emojis));
    q.addBindValue(s.card ? encode(s.card->toJson()) : QString());
    q.addBindValue(s.poll ? encode(s.poll->toJson()) : QString());
    q.addBindValue(notNull(models::contentKindToString(classified.kind)));
    q.addBindValue(classified.primaryAspect ? QVariant(*classified.primaryAspect)
                                            : QVariant());
    q.addBindValue(classified.primaryDuration ? QVariant(*classified.primaryDuration)
                                              : QVariant());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.addBindValue(s.inReplyToAccountId ? QVariant(*s.inReplyToAccountId) : QVariant());
    QJsonArray reactions;
    for (const models::Reaction& r : s.reactions) {
        reactions.append(r.toJson());
    }
    q.addBindValue(encodeArray(reactions));
    q.addBindValue(s.event ? QVariant(encode(s.event->toJson())) : QVariant());
    QVariant application;
    if (s.application) {
        QJsonObject app{{QStringLiteral("name"), s.application->name}};
        if (s.application->website) {
            app[u"website"] = s.application->website->toString();
        }
        application = encode(app);
    }
    q.addBindValue(application);
    q.addBindValue(notNull(s.quoteState));
    q.addBindValue(s.dislikesCount ? QVariant(*s.dislikesCount) : QVariant());

    if (!q.exec()) {
        qWarning("status write failed: %s", qPrintable(q.lastError().text()));
        db_.report(q.lastError());
        return false;
    }
    // A boost carries its target, which is a status in its own right and must
    // be stored once — 04 §3. So is the post a quote embeds.
    if (s.reblog && !writeStatus(db, accountId, *s.reblog)) {
        return false;
    }
    if (s.quote && s.quote->id != s.id && !writeStatus(db, accountId, *s.quote)) {
        return false;
    }
    return true;
}

/// Positions advance by a stride rather than by one, so there is always room
/// to place a row *between* two existing ones. A gap marker has to sit
/// between the page just fetched and the cache below it, and with a stride of
/// 1 there is no such integer.
static constexpr qint64 kPositionStride = 1024;

qint64 TimelineRepository::nextPosition(QSqlDatabase& db, const QString& accountId,
                                        const QString& key, bool atHead)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT COALESCE(MAX(position), 0), COALESCE(MIN(position), 0) "
        "FROM timeline_entry WHERE account_id = ? AND timeline_key = ?"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.exec();
    if (!q.next()) {
        return 0;
    }
    const qint64 highest = q.value(0).toLongLong();
    const qint64 lowest  = q.value(1).toLongLong();
    // 04 §3 — position comes from a per-timeline descending counter rather
    // than from created_at, because boosts sort by boost time and the
    // server's order is authoritative.
    return atHead ? highest + kPositionStride : lowest - kPositionStride;
}

MergeResult TimelineRepository::merge(const QString& accountId,
                                      const QString& timelineKey,
                                      const QList<models::Status>& page,
                                      bool atHead, bool pageWasFull, bool anchored)
{
    MergeResult result;
    if (page.isEmpty()) {
        return result;
    }
    QSqlDatabase db = db_.connection();
    if (!db.transaction()) {
        return result;
    }

    const bool cacheWasEmpty = newestId(accountId, timelineKey).isEmpty();

    // Captured before anything is written: does the page share a post with
    // what is already cached? A shared post proves the two ranges touch.
    bool overlaps = false;
    {
        QStringList placeholders;
        for (qsizetype i = 0; i < page.size(); ++i) {
            placeholders.append(QStringLiteral("?"));
        }
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM timeline_entry WHERE account_id = ? "
            "AND timeline_key = ? AND is_gap_marker = 0 AND status_server_id IN (%1)")
                      .arg(placeholders.join(u',')));
        q.addBindValue(accountId);
        q.addBindValue(timelineKey);
        for (const models::Status& s : page) {
            q.addBindValue(s.id);
        }
        if (q.exec() && q.next()) {
            overlaps = q.value(0).toInt() > 0;
        }
    }

    // The gap marker is placed between the top of the existing cache and
    // the bottom of the page being added.
    qint64 highestBefore = 0;
    {
        QSqlQuery top(db);
        top.prepare(QStringLiteral(
            "SELECT COALESCE(MAX(position), 0) FROM timeline_entry "
            "WHERE account_id = ? AND timeline_key = ?"));
        top.addBindValue(accountId);
        top.addBindValue(timelineKey);
        top.exec();
        if (top.next()) {
            highestBefore = top.value(0).toLongLong();
        }
    }

    const qint64 startPosition = nextPosition(db, accountId, timelineKey, atHead);
    qint64 position = startPosition;

    // Head insertions count upward from the highest existing position, in
    // reverse page order, so the newest row keeps the highest position.
    QList<models::Status> ordered = page;
    if (atHead) {
        std::reverse(ordered.begin(), ordered.end());
    }

    for (const models::Status& s : ordered) {
        if (!writeStatus(db, accountId, s)) {
            db.rollback();
            return result;
        }
        QSqlQuery entry(db);
        entry.prepare(QStringLiteral(
            "INSERT INTO timeline_entry (account_id, timeline_key, "
            " status_server_id, position, inserted_at, is_gap_marker) "
            "VALUES (?,?,?,?,?,0) "
            "ON CONFLICT(account_id, timeline_key, status_server_id) DO NOTHING"));
        entry.addBindValue(accountId);
        entry.addBindValue(timelineKey);
        entry.addBindValue(s.id);
        entry.addBindValue(position);
        position += atHead ? kPositionStride : -kPositionStride;
        entry.addBindValue(QDateTime::currentSecsSinceEpoch());
        if (!entry.exec()) {
            db.rollback();
            return result;
        }
        if (entry.numRowsAffected() > 0) {
            ++result.inserted;
            result.insertedIds.append(s.id);
        } else {
            ++result.updated;
        }
    }
    if (atHead) {
        std::reverse(result.insertedIds.begin(), result.insertedIds.end());
    }

    // 04 §3 / 08 §8 rule 2 — a full page arriving at the head that shares
    // nothing with the cache may have skipped posts between the two. Insert
    // a gap marker rather than joining: silently joining two disjoint
    // ranges is how a timeline grows invisible holes. Decided by overlap,
    // not by comparing ids, which are not comparable as numbers (04 §2
    // rule 4).
    if (atHead && pageWasFull && !anchored && !cacheWasEmpty && !overlaps) {
        QSqlQuery gap(db);
        gap.prepare(QStringLiteral(
            "INSERT INTO timeline_entry (account_id, timeline_key, "
            " status_server_id, position, inserted_at, is_gap_marker) "
            "VALUES (?,?,?,?,?,1) "
            "ON CONFLICT(account_id, timeline_key, status_server_id) DO NOTHING"));
        gap.addBindValue(accountId);
        gap.addBindValue(timelineKey);
        gap.addBindValue(QStringLiteral("gap:%1").arg(page.last().id));
        // Exactly where the hole is: below the page just written and
        // above what was already cached.
        gap.addBindValue((highestBefore + startPosition) / 2);
        gap.addBindValue(QDateTime::currentSecsSinceEpoch());
        if (gap.exec() && gap.numRowsAffected() > 0) {
            result.gapInserted = true;
        }
    }

    if (!db.commit()) {
        return result;
    }
    Q_EMIT timelineChanged(accountId, timelineKey);
    return result;
}

QList<TimelineEntry> TimelineRepository::entries(const QString& accountId,
                                                 const QString& timelineKey, int limit)
{
    QList<TimelineEntry> out;
    const QList<TimelineRow> all = rows(accountId, timelineKey, limit);
    QStringList ids;
    for (const TimelineRow& row : all) {
        if (!row.isGapMarker) {
            ids.append(row.statusId);
        }
    }
    QHash<QString, models::Status> found = statusesById(accountId, ids);
    for (qsizetype i = 0; i < all.size(); ++i) {
        const TimelineRow& row = all.at(i);
        if (row.isGapMarker) {
            // A gap at the very bottom of what is shown has nothing below it
            // to load towards yet; paging older reaches it. One between two
            // posts is drawn, and only once where a deletion took all the
            // posts between two.
            if (!out.isEmpty() && !out.last().isGap() && i + 1 < all.size()) {
                TimelineEntry gap;
                gap.gapId = row.statusId;
                out.append(gap);
            }
            continue;
        }
        if (const auto it = found.find(row.statusId); it != found.end()) {
            TimelineEntry entry;
            entry.status = std::move(*it);
            out.append(std::move(entry));
        }
    }
    return out;
}

namespace {

std::optional<qint64> gapPosition(QSqlDatabase& db, const QString& accountId,
                                  const QString& key, const QString& gapId)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT position FROM timeline_entry WHERE account_id = ? AND timeline_key = ? "
        "AND is_gap_marker = 1 AND status_server_id = ?"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.addBindValue(gapId);
    if (q.exec() && q.next()) {
        return q.value(0).toLongLong();
    }
    return std::nullopt;
}

QString neighbour(QSqlDatabase& db, const QString& accountId, const QString& key,
                  qint64 position, bool above)
{
    QSqlQuery q(db);
    q.prepare(above
        ? QStringLiteral("SELECT status_server_id FROM timeline_entry WHERE account_id = ? "
                         "AND timeline_key = ? AND is_gap_marker = 0 AND position > ? "
                         "ORDER BY position ASC LIMIT 1")
        : QStringLiteral("SELECT status_server_id FROM timeline_entry WHERE account_id = ? "
                         "AND timeline_key = ? AND is_gap_marker = 0 AND position < ? "
                         "ORDER BY position DESC LIMIT 1"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.addBindValue(position);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

}  // namespace

std::optional<GapBounds> TimelineRepository::gapBounds(const QString& accountId,
                                                       const QString& timelineKey,
                                                       const QString& gapId)
{
    QSqlDatabase db = db_.connection();
    const auto position = gapPosition(db, accountId, timelineKey, gapId);
    if (!position) {
        return std::nullopt;
    }
    GapBounds bounds;
    bounds.above = neighbour(db, accountId, timelineKey, *position, true);
    bounds.below = neighbour(db, accountId, timelineKey, *position, false);
    if (bounds.above.isEmpty()) {
        return std::nullopt;
    }
    return bounds;
}

GapFill TimelineRepository::fillGap(const QString& accountId, const QString& timelineKey,
                                    const QString& gapId,
                                    const QList<models::Status>& page, bool pageWasFull)
{
    GapFill result;
    QSqlDatabase db = db_.connection();
    const auto gapAt = gapPosition(db, accountId, timelineKey, gapId);
    if (!gapAt) {
        result.closed = true;
        return result;
    }
    if (!db.transaction()) {
        return result;
    }

    // Room for the page between the marker and the post above it: every
    // entry above moves up by the page's height. Their order is unchanged,
    // and positions are never shown, only compared.
    const qint64 shift = (page.size() + 1) * kPositionStride;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "UPDATE timeline_entry SET position = position + ? WHERE account_id = ? "
            "AND timeline_key = ? AND position > ?"));
        q.addBindValue(shift);
        q.addBindValue(accountId);
        q.addBindValue(timelineKey);
        q.addBindValue(*gapAt);
        if (!q.exec()) {
            db.rollback();
            return result;
        }
    }

    bool reachedCache = false;
    qint64 position = *gapAt + page.size() * kPositionStride;
    QString lowestWritten;
    for (const models::Status& s : page) {
        if (!writeStatus(db, accountId, s)) {
            db.rollback();
            return result;
        }
        QSqlQuery entry(db);
        entry.prepare(QStringLiteral(
            "INSERT INTO timeline_entry (account_id, timeline_key, "
            " status_server_id, position, inserted_at, is_gap_marker) "
            "VALUES (?,?,?,?,?,0) "
            "ON CONFLICT(account_id, timeline_key, status_server_id) DO NOTHING"));
        entry.addBindValue(accountId);
        entry.addBindValue(timelineKey);
        entry.addBindValue(s.id);
        entry.addBindValue(position);
        entry.addBindValue(QDateTime::currentSecsSinceEpoch());
        position -= kPositionStride;
        if (!entry.exec()) {
            db.rollback();
            return result;
        }
        if (entry.numRowsAffected() > 0) {
            ++result.inserted;
            lowestWritten = s.id;
        } else {
            // Already cached, so already below the hole: the page has
            // reached the posts under it.
            reachedCache = true;
        }
    }

    result.closed = !pageWasFull || reachedCache || page.isEmpty();
    QSqlQuery marker(db);
    if (result.closed) {
        marker.prepare(QStringLiteral(
            "DELETE FROM timeline_entry WHERE account_id = ? AND timeline_key = ? "
            "AND is_gap_marker = 1 AND status_server_id = ?"));
        marker.addBindValue(accountId);
        marker.addBindValue(timelineKey);
        marker.addBindValue(gapId);
    } else {
        // Still a hole, now under the page just written. Renamed for the
        // post above it, as every marker is.
        marker.prepare(QStringLiteral(
            "UPDATE timeline_entry SET status_server_id = ? WHERE account_id = ? "
            "AND timeline_key = ? AND is_gap_marker = 1 AND status_server_id = ?"));
        marker.addBindValue(QStringLiteral("gap:%1").arg(lowestWritten));
        marker.addBindValue(accountId);
        marker.addBindValue(timelineKey);
        marker.addBindValue(gapId);
    }
    if (!marker.exec() || !db.commit()) {
        db.rollback();
        return {};
    }
    Q_EMIT timelineChanged(accountId, timelineKey);
    return result;
}

QString TimelineRepository::marker(const QString& accountId, const QString& timeline)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral(
        "SELECT last_read_id FROM marker WHERE account_id = ? AND timeline = ?"));
    q.addBindValue(accountId);
    q.addBindValue(timeline);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

void TimelineRepository::setMarker(const QString& accountId, const QString& timeline,
                                   const QString& lastReadId)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral(
        "INSERT INTO marker (account_id, timeline, last_read_id, updated_at) "
        "VALUES (?,?,?,?) ON CONFLICT(account_id, timeline) DO UPDATE SET "
        "last_read_id = excluded.last_read_id, updated_at = excluded.updated_at"));
    q.addBindValue(accountId);
    q.addBindValue(timeline);
    q.addBindValue(lastReadId);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

QHash<QString, int> TimelineRepository::raisedNotifications(const QString& accountId)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral("SELECT server_id, group_count FROM notification "
                             "WHERE account_id = ? AND raised_locally = 1"));
    q.addBindValue(accountId);
    QHash<QString, int> out;
    if (q.exec()) {
        while (q.next()) {
            out.insert(q.value(0).toString(), q.value(1).toInt());
        }
    }
    return out;
}

void TimelineRepository::markNotificationsRaised(const QString& accountId,
                                                 const QList<RaisedNotification>& raised)
{
    QSqlDatabase db = db_.connection();
    db.transaction();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT INTO notification (account_id, server_id, kind, created_at, group_count, "
        " raised_locally) VALUES (?,?,?,?,?,1) "
        "ON CONFLICT(account_id, server_id) DO UPDATE SET "
        " group_count = excluded.group_count, raised_locally = 1"));
    for (const RaisedNotification& n : raised) {
        q.addBindValue(accountId);
        q.addBindValue(n.id);
        q.addBindValue(n.kind);
        q.addBindValue(n.createdAt.isValid() ? n.createdAt.toSecsSinceEpoch()
                                             : QDateTime::currentSecsSinceEpoch());
        q.addBindValue(n.groupCount);
        q.exec();
    }
    QSqlQuery prune(db);
    prune.prepare(QStringLiteral(
        "DELETE FROM notification WHERE account_id = ? AND created_at < ?"));
    prune.addBindValue(accountId);
    prune.addBindValue(QDateTime::currentSecsSinceEpoch() - 30 * 24 * 3600);
    prune.exec();
    db.commit();
}

QList<TimelineRow> TimelineRepository::rows(const QString& accountId,
                                            const QString& timelineKey, int limit)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT status_server_id, is_gap_marker, position FROM timeline_entry "
        "WHERE account_id = ? AND timeline_key = ? "
        "ORDER BY position DESC LIMIT ?"));
    q.addBindValue(accountId);
    q.addBindValue(timelineKey);
    q.addBindValue(limit);
    q.exec();

    QList<TimelineRow> out;
    while (q.next()) {
        out.append({q.value(0).toString(), q.value(1).toBool(),
                    q.value(2).toLongLong()});
    }
    return out;
}

namespace {

// Every column writeStatus() fills is read back. A field written and never
// read is a field the cache silently drops: a boost painted from cache used
// to be its empty wrapper, and a poll, a link card or a mention vanished on
// the first reload.
constexpr auto kStatusColumns =
    "server_id, uri, url, created_at, content, spoiler_text, "
    "visibility, sensitive, replies_count, reblogs_count, favourites_count, "
    "favourited, reblogged, bookmarked, author_json, attachments_json, "
    "tags_json, edited_at, language, pinned, muted, in_reply_to_id, "
    "in_reply_to_account_id, reblog_of_id, quote_of_id, mentions_json, "
    "emojis_json, card_json, poll_json, reactions_json, event_json, "
    "application_json, quote_state, dislikes_count";

QJsonObject objectAt(const QSqlQuery& q, int column)
{
    const QString json = q.value(column).toString();
    return json.isEmpty() ? QJsonObject{} : QJsonDocument::fromJson(json.toUtf8()).object();
}

template <typename T>
QList<T> listAt(const QSqlQuery& q, int column)
{
    const QString json = q.value(column).toString();
    if (json.size() <= 2) {
        return {};   // "[]", or nothing
    }
    return models::lossyArray<T>(QJsonDocument::fromJson(json.toUtf8()).array());
}

struct StoredStatus {
    models::Status status;
    QString reblogOf;
};

StoredStatus readRow(const QSqlQuery& q)
{
    StoredStatus row;
    models::Status& s = row.status;
    s.id  = q.value(0).toString();
    s.uri = q.value(1).toString();
    if (const QString url = q.value(2).toString(); !url.isEmpty()) {
        s.url = QUrl(url);
    }
    s.createdAt   = QDateTime::fromSecsSinceEpoch(q.value(3).toLongLong(), QTimeZone::UTC);
    s.content     = q.value(4).toString();
    s.spoilerText = q.value(5).toString();
    s.visibilityRaw = q.value(6).toString();
    s.visibility  = models::visibilityFromString(s.visibilityRaw);
    s.sensitive   = q.value(7).toBool();
    s.repliesCount    = q.value(8).toInt();
    s.reblogsCount    = q.value(9).toInt();
    s.favouritesCount = q.value(10).toInt();
    s.favourited  = q.value(11).toBool();
    s.reblogged   = q.value(12).toBool();
    s.bookmarked  = q.value(13).toBool();
    if (auto a = models::Account::fromJson(objectAt(q, 14))) {
        s.account = std::move(a.value());
    }
    s.attachments = listAt<models::MediaAttachment>(q, 15);
    s.tags        = listAt<models::Tag>(q, 16);
    if (q.value(17).toLongLong() > 0) {
        s.editedAt = QDateTime::fromSecsSinceEpoch(q.value(17).toLongLong(), QTimeZone::UTC);
    }
    s.language = q.value(18).toString();
    s.pinned   = q.value(19).toBool();
    s.muted    = q.value(20).toBool();
    if (const QString v = q.value(21).toString(); !v.isEmpty()) {
        s.inReplyToId = v;
    }
    if (const QString v = q.value(22).toString(); !v.isEmpty()) {
        s.inReplyToAccountId = v;
    }
    row.reblogOf = q.value(23).toString();
    if (const QString v = q.value(24).toString(); !v.isEmpty()) {
        s.quoteOfId = v;
    }
    s.mentions = listAt<models::Mention>(q, 25);
    s.emojis   = listAt<models::CustomEmoji>(q, 26);
    if (const QJsonObject card = objectAt(q, 27); !card.isEmpty()) {
        if (auto c = models::Card::fromJson(card)) {
            s.card = std::move(c.value());
        }
    }
    if (const QJsonObject poll = objectAt(q, 28); !poll.isEmpty()) {
        if (auto p = models::Poll::fromJson(poll)) {
            s.poll = std::move(p.value());
        }
    }
    s.reactions = listAt<models::Reaction>(q, 29);
    if (const QJsonObject event = objectAt(q, 30); !event.isEmpty()) {
        s.event = models::StatusEvent::fromJson(event);
    }
    if (const QJsonObject app = objectAt(q, 31); !app.isEmpty()) {
        s.application = models::StatusApplication{app[u"name"].toString(),
                                                  models::readUrl(app[u"website"])};
    }
    s.quoteState = q.value(32).toString();
    if (!q.value(33).isNull()) {
        s.dislikesCount = q.value(33).toInt();
    }
    return row;
}

/// The quoted post may be drawn: the server said so, or said nothing at all
/// (the shape that embeds the post bare).
bool showsQuote(const models::Status& s)
{
    return s.quoteState.isEmpty() || s.quoteState == QLatin1String("accepted");
}

}  // namespace

std::optional<models::Status> TimelineRepository::status(const QString& accountId,
                                                          const QString& serverId)
{
    auto found = statusesById(accountId, {serverId});
    const auto it = found.find(serverId);
    return it == found.end() ? std::nullopt : std::optional{std::move(*it)};
}

QHash<QString, models::Status> TimelineRepository::statusesById(const QString& accountId,
                                                                const QStringList& ids)
{
    QSqlDatabase db = db_.connection();
    QHash<QString, StoredStatus> rows;
    const auto load = [&](const QSet<QString>& wanted) {
        const QStringList missing = [&] {
            QStringList out;
            for (const QString& id : wanted) {
                if (!id.isEmpty() && !rows.contains(id)) {
                    out.append(id);
                }
            }
            return out;
        }();
        constexpr qsizetype kChunk = 400;   // well under SQLite's limit of variables
        for (qsizetype from = 0; from < missing.size(); from += kChunk) {
            const QStringList chunk = missing.mid(from, kChunk);
            QSqlQuery q(db);
            q.setForwardOnly(true);
            q.prepare(QStringLiteral("SELECT %1 FROM status WHERE account_id = ? "
                                     "AND server_id IN (%2)")
                          .arg(QLatin1String(kStatusColumns),
                               QStringList(chunk.size(), QStringLiteral("?")).join(u',')));
            q.addBindValue(accountId);
            for (const QString& id : chunk) {
                q.addBindValue(id);
            }
            if (!q.exec()) {
                db_.report(q.lastError());
                return;
            }
            while (q.next()) {
                StoredStatus row = readRow(q);
                const QString id = row.status.id;
                rows.insert(id, std::move(row));
            }
        }
    };

    // The posts, then what they boost, then what either quotes: three reads
    // however many posts there are. One level of each: a boost of a boost is
    // not a thing the server sends, and a cycle in a damaged cache must not
    // recurse.
    load(QSet<QString>(ids.begin(), ids.end()));
    QSet<QString> next;
    for (const StoredStatus& row : std::as_const(rows)) {
        next.insert(row.reblogOf);
    }
    load(next);
    next.clear();
    for (const StoredStatus& row : std::as_const(rows)) {
        if (row.status.quoteOfId && showsQuote(row.status)) {
            next.insert(*row.status.quoteOfId);
        }
    }
    load(next);

    const auto withQuote = [&rows](models::Status s) {
        if (s.quoteOfId && *s.quoteOfId != s.id && showsQuote(s)) {
            if (const auto it = rows.constFind(*s.quoteOfId); it != rows.cend()) {
                s.quote = std::make_shared<const models::Status>(it->status);
            }
        }
        return s;
    };
    QHash<QString, models::Status> out;
    out.reserve(ids.size());
    for (const QString& id : ids) {
        const auto it = rows.constFind(id);
        if (it == rows.cend() || out.contains(id)) {
            continue;
        }
        models::Status s = withQuote(it->status);
        if (it->reblogOf != id) {
            if (const auto inner = rows.constFind(it->reblogOf); inner != rows.cend()) {
                s.reblog = std::make_shared<const models::Status>(withQuote(inner->status));
            }
        }
        out.insert(id, std::move(s));
    }
    return out;
}

int TimelineRepository::removeStatusesByAuthor(const QString& accountId,
                                               const QString& authorId)
{
    if (authorId.isEmpty()) {
        return 0;
    }
    QSqlDatabase db = db_.connection();
    // The author is in author_json; the ids are collected first so the
    // boosts wrapping their posts (written by somebody else) go too.
    QStringList ids;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT server_id FROM status WHERE account_id = ? "
            " AND json_extract(author_json, '$.id') = ?"));
        q.addBindValue(accountId);
        q.addBindValue(authorId);
        q.exec();
        while (q.next()) {
            ids.append(q.value(0).toString());
        }
    }
    int removed = 0;
    for (const QString& id : std::as_const(ids)) {
        removed += removeStatus(accountId, id);
    }
    return removed;
}

QList<models::Status> TimelineRepository::statuses(const QString& accountId,
                                                    const QString& timelineKey,
                                                    int limit)
{
    QList<models::Status> out;
    for (TimelineEntry& entry : entries(accountId, timelineKey, limit)) {
        if (!entry.isGap()) {
            out.append(std::move(entry.status));
        }
    }
    return out;
}

QString TimelineRepository::newestId(const QString& accountId, const QString& key)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT status_server_id FROM timeline_entry "
        "WHERE account_id = ? AND timeline_key = ? AND is_gap_marker = 0 "
        "ORDER BY position DESC LIMIT 1"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.exec();
    return q.next() ? q.value(0).toString() : QString();
}

QString TimelineRepository::oldestId(const QString& accountId, const QString& key)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT status_server_id FROM timeline_entry "
        "WHERE account_id = ? AND timeline_key = ? AND is_gap_marker = 0 "
        "ORDER BY position ASC LIMIT 1"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.exec();
    return q.next() ? q.value(0).toString() : QString();
}

bool TimelineRepository::hasGap(const QString& accountId, const QString& key)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM timeline_entry "
        "WHERE account_id = ? AND timeline_key = ? AND is_gap_marker = 1"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.exec();
    return q.next() && q.value(0).toInt() > 0;
}

bool TimelineRepository::clearGap(const QString& accountId, const QString& key,
                                  const QString& atStatusId)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "DELETE FROM timeline_entry WHERE account_id = ? AND timeline_key = ? "
        "AND is_gap_marker = 1 AND status_server_id = ?"));
    q.addBindValue(accountId);
    q.addBindValue(key);
    q.addBindValue(atStatusId);
    const bool ok = q.exec();
    if (ok && q.numRowsAffected() > 0) {
        Q_EMIT timelineChanged(accountId, key);
    }
    return ok;
}

int TimelineRepository::removeStatus(const QString& accountId, const QString& serverId)
{
    QSqlDatabase db = db_.connection();
    // A boost of a deleted post has nothing left to show: it goes with it.
    QStringList boosts;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT server_id FROM status WHERE account_id = ? AND reblog_of_id = ?"));
        q.addBindValue(accountId);
        q.addBindValue(serverId);
        q.exec();
        while (q.next()) {
            boosts.append(q.value(0).toString());
        }
    }
    int boostEntries = 0;
    for (const QString& boost : std::as_const(boosts)) {
        if (boost != serverId) {
            boostEntries += removeStatus(accountId, boost);
        }
    }
    if (!db.transaction()) {
        return boostEntries;
    }
    QSqlQuery entries(db);
    entries.prepare(QStringLiteral(
        "DELETE FROM timeline_entry WHERE account_id = ? AND status_server_id = ?"));
    entries.addBindValue(accountId);
    entries.addBindValue(serverId);
    entries.exec();
    const int removed = entries.numRowsAffected();

    QSqlQuery statusRow(db);
    statusRow.prepare(QStringLiteral(
        "DELETE FROM status WHERE account_id = ? AND server_id = ?"));
    statusRow.addBindValue(accountId);
    statusRow.addBindValue(serverId);
    statusRow.exec();

    db.commit();
    return removed + boostEntries;
}

bool TimelineRepository::setInteraction(const QString& accountId,
                                        const QString& serverId,
                                        const QString& column, bool value,
                                        int countDelta)
{
    static const QStringList allowed{
        QStringLiteral("favourited"), QStringLiteral("reblogged"),
        QStringLiteral("bookmarked"), QStringLiteral("pinned"),
        QStringLiteral("muted")};
    if (!allowed.contains(column)) {
        return false;   // never interpolate an unvetted column name
    }
    static const QHash<QString, QString> counters{
        {QStringLiteral("favourited"), QStringLiteral("favourites_count")},
        {QStringLiteral("reblogged"),  QStringLiteral("reblogs_count")}};

    QSqlDatabase db = db_.connection();
    QString sql = QStringLiteral("UPDATE status SET %1 = ?").arg(column);
    if (countDelta != 0 && counters.contains(column)) {
        sql += QStringLiteral(", %1 = MAX(0, %1 + ?)").arg(counters.value(column));
    }
    sql += QStringLiteral(" WHERE account_id = ? AND server_id = ?");

    QSqlQuery q(db);
    q.prepare(sql);
    q.addBindValue(value);
    if (countDelta != 0 && counters.contains(column)) {
        q.addBindValue(countDelta);
    }
    q.addBindValue(accountId);
    q.addBindValue(serverId);
    return q.exec();
}

bool TimelineRepository::updateStatus(const QString& accountId, const models::Status& s)
{
    QSqlDatabase db = db_.connection();
    return writeStatus(db, accountId, s);
}

int TimelineRepository::count(const QString& accountId, const QString& timelineKey)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM timeline_entry WHERE account_id = ? AND timeline_key = ?"));
    q.addBindValue(accountId);
    q.addBindValue(timelineKey);
    q.exec();
    return q.next() ? q.value(0).toInt() : 0;
}

}  // namespace aloha::store
