// SPDX-License-Identifier: MIT
#include "aloha/store/TimelineRepository.h"

#include "aloha/html/Parser.h"
#include "aloha/models/ContentClassifier.h"

#include <QJsonArray>
#include <QJsonDocument>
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
        " primary_media_duration, cached_at) "
        "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account_id, server_id) DO UPDATE SET "
        " content=excluded.content, plain_text=excluded.plain_text, "
        " edited_at=excluded.edited_at, replies_count=excluded.replies_count, "
        " reblogs_count=excluded.reblogs_count, "
        " favourites_count=excluded.favourites_count, "
        " favourited=excluded.favourited, reblogged=excluded.reblogged, "
        " bookmarked=excluded.bookmarked, pinned=excluded.pinned, "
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

    if (!q.exec()) {
        qWarning("status write failed: %s", qPrintable(q.lastError().text()));
        return false;
    }
    // A boost carries its target, which is a status in its own right and must
    // be stored once — 04 §3.
    if (s.reblog) {
        return writeStatus(db, accountId, *s.reblog);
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
                                      bool atHead, bool pageWasFull)
{
    MergeResult result;
    if (page.isEmpty()) {
        return result;
    }
    QSqlDatabase db = db_.connection();
    if (!db.transaction()) {
        return result;
    }

    const QString newestCached = newestId(accountId, timelineKey);
    const QString oldestCached = oldestId(accountId, timelineKey);

    // Captured before anything is written: the gap marker is placed between
    // the top of the existing cache and the bottom of the page being added.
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
        } else {
            ++result.updated;
        }
    }

    // 04 §3 / 08 §8 rule 2 — a full page arriving at the head, over a cache
    // whose newest entry is older than the oldest row returned, means there
    // may be more between them. Insert a gap marker rather than joining:
    // silently joining two disjoint ranges is how a timeline grows invisible
    // holes.
    if (atHead && pageWasFull && !newestCached.isEmpty()) {
        const QString oldestInPage = page.last().id;
        const bool disjoint = oldestInPage > newestCached;
        if (disjoint) {
            QSqlQuery gap(db);
            gap.prepare(QStringLiteral(
                "INSERT INTO timeline_entry (account_id, timeline_key, "
                " status_server_id, position, inserted_at, is_gap_marker) "
                "VALUES (?,?,?,?,?,1) "
                "ON CONFLICT(account_id, timeline_key, status_server_id) DO NOTHING"));
            gap.addBindValue(accountId);
            gap.addBindValue(timelineKey);
            gap.addBindValue(QStringLiteral("gap:%1").arg(oldestInPage));
            // Exactly where the hole is: below the page just written and
            // above what was already cached.
            gap.addBindValue((highestBefore + startPosition) / 2);
            gap.addBindValue(QDateTime::currentSecsSinceEpoch());
            if (gap.exec() && gap.numRowsAffected() > 0) {
                result.gapInserted = true;
            }
        }
    }
    Q_UNUSED(oldestCached)

    if (!db.commit()) {
        return result;
    }
    Q_EMIT timelineChanged(accountId, timelineKey);
    return result;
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

std::optional<models::Status> TimelineRepository::status(const QString& accountId,
                                                          const QString& serverId)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT server_id, uri, url, created_at, content, spoiler_text, "
        " visibility, sensitive, replies_count, reblogs_count, favourites_count, "
        " favourited, reblogged, bookmarked, author_json, attachments_json, "
        " tags_json, content_kind, plain_text "
        "FROM status WHERE account_id = ? AND server_id = ?"));
    q.addBindValue(accountId);
    q.addBindValue(serverId);
    q.exec();
    if (!q.next()) {
        return std::nullopt;
    }
    models::Status s;
    s.id          = q.value(0).toString();
    s.uri         = q.value(1).toString();
    const QString url = q.value(2).toString();
    if (!url.isEmpty()) {
        s.url = QUrl(url);
    }
    s.createdAt   = QDateTime::fromSecsSinceEpoch(q.value(3).toLongLong(),
                                                  QTimeZone::UTC);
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

    const QJsonObject author =
        QJsonDocument::fromJson(q.value(14).toString().toUtf8()).object();
    if (auto a = models::Account::fromJson(author)) {
        s.account = std::move(a.value());
    }
    const QJsonArray attachments =
        QJsonDocument::fromJson(q.value(15).toString().toUtf8()).array();
    s.attachments = models::lossyArray<models::MediaAttachment>(attachments);
    const QJsonArray tags =
        QJsonDocument::fromJson(q.value(16).toString().toUtf8()).array();
    s.tags = models::lossyArray<models::Tag>(tags);
    return s;
}

QList<models::Status> TimelineRepository::statuses(const QString& accountId,
                                                    const QString& timelineKey,
                                                    int limit)
{
    QList<models::Status> out;
    for (const TimelineRow& row : rows(accountId, timelineKey, limit)) {
        if (row.isGapMarker) {
            continue;
        }
        if (auto s = status(accountId, row.statusId)) {
            out.append(std::move(*s));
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
    if (!db.transaction()) {
        return 0;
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
    return removed;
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
