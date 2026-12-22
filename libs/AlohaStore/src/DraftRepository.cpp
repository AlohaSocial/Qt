// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/store/DraftRepository.h"

#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QTimeZone>

namespace aloha::store {
namespace {

Draft read(const QSqlQuery& q)
{
    Draft d;
    d.id = q.value(0).toString();
    d.accountId = q.value(1).toString();
    d.body = q.value(2).toString();
    d.spoilerText = q.value(3).toString();
    d.visibility = q.value(4).toString();
    d.inReplyToId = q.value(5).toString();
    d.mediaJson = q.value(6).toString();
    d.pollJson = q.value(7).toString();
    if (!q.value(8).isNull()) {
        d.scheduledAt = QDateTime::fromSecsSinceEpoch(q.value(8).toLongLong(), QTimeZone::UTC);
    }
    d.idempotencyKey = q.value(9).toString();
    d.queuedForSend = q.value(10).toInt() != 0;
    d.updatedAt = QDateTime::fromMSecsSinceEpoch(q.value(11).toLongLong(), QTimeZone::UTC);
    d.extra = QJsonDocument::fromJson(q.value(12).toString().toUtf8()).object();
    return d;
}

const char* const kColumns =
    "id, account_id, body, spoiler_text, visibility, in_reply_to_id, media_json, poll_json, "
    "scheduled_at, idempotency_key, queued_for_send, updated_at, extra_json";

}  // namespace

DraftRepository::DraftRepository(Database& db, QObject* parent) : QObject(parent), db_(db) {}

bool DraftRepository::save(Draft d)
{
    if (d.id.isEmpty() || d.accountId.isEmpty()) {
        return false;
    }
    d.updatedAt = QDateTime::currentDateTimeUtc();
    return write(d);
}

bool DraftRepository::isStill(const QString& id, const QDateTime& expected) const
{
    const std::optional<Draft> now = get(id);
    return now ? expected.isValid() && now->updatedAt == expected : !expected.isValid();
}

bool DraftRepository::saveSynced(const Draft& d, const QDateTime& expected)
{
    return !d.id.isEmpty() && !d.accountId.isEmpty() && d.updatedAt.isValid() && isStill(d.id, expected) && write(d);
}

bool DraftRepository::removeSynced(const QString& id, const QDateTime& expected)
{
    return isStill(id, expected) && remove(id);
}

bool DraftRepository::write(const Draft& d)
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO draft (%1) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)")
                  .arg(QLatin1String(kColumns)));
    q.addBindValue(d.id);
    q.addBindValue(d.accountId);
    q.addBindValue(d.body);
    q.addBindValue(d.spoilerText);
    q.addBindValue(d.visibility);
    q.addBindValue(d.inReplyToId.isEmpty() ? QVariant() : QVariant(d.inReplyToId));
    q.addBindValue(d.mediaJson.isEmpty() ? QStringLiteral("[]") : d.mediaJson);
    q.addBindValue(d.pollJson.isEmpty() ? QVariant() : QVariant(d.pollJson));
    q.addBindValue(d.scheduledAt.isValid() ? QVariant(d.scheduledAt.toSecsSinceEpoch()) : QVariant());
    q.addBindValue(d.idempotencyKey);
    q.addBindValue(d.queuedForSend ? 1 : 0);
    q.addBindValue(d.updatedAt.toMSecsSinceEpoch());
    q.addBindValue(QString::fromUtf8(QJsonDocument(d.extra).toJson(QJsonDocument::Compact)));
    if (!q.exec()) {
        return false;
    }
    Q_EMIT changed(d.accountId);
    return true;
}

bool DraftRepository::remove(const QString& id)
{
    const std::optional<Draft> existing = get(id);
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM draft WHERE id = ?"));
    q.addBindValue(id);
    const bool ok = q.exec();
    if (ok && existing) {
        Q_EMIT changed(existing->accountId);
    }
    return ok;
}

std::optional<Draft> DraftRepository::get(const QString& id) const
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT %1 FROM draft WHERE id = ?").arg(QLatin1String(kColumns)));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        return read(q);
    }
    return std::nullopt;
}

QList<Draft> DraftRepository::drafts(const QString& accountId) const
{
    return query(accountId, false);
}

QList<Draft> DraftRepository::outbox(const QString& accountId) const
{
    return query(accountId, true);
}

QStringList DraftRepository::mediaOfAll() const
{
    QStringList out;
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT media_json FROM draft WHERE media_json <> '[]'"))) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

QStringList DraftRepository::outboxAccounts() const
{
    QStringList out;
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT DISTINCT account_id FROM draft WHERE queued_for_send = 1"))) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

QList<Draft> DraftRepository::query(const QString& accountId, bool queuedOnly) const
{
    QSqlDatabase db = db_.connection();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT %1 FROM draft WHERE account_id = ? %2 ORDER BY updated_at %3")
                  .arg(QLatin1String(kColumns),
                       queuedOnly ? QStringLiteral("AND queued_for_send = 1") : QString(),
                       queuedOnly ? QStringLiteral("ASC") : QStringLiteral("DESC")));
    q.addBindValue(accountId);
    QList<Draft> out;
    if (q.exec()) {
        while (q.next()) {
            out.append(read(q));
        }
    }
    return out;
}

}  // namespace aloha::store
