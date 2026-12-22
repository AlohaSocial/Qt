// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/store/Maintenance.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QThread>

namespace aloha::store {
namespace {

constexpr qsizetype kBatch = 200;
constexpr qint64 kDay = 24 * 3600;

class Pass {
public:
    Pass(Database& database, const std::atomic_bool& cancelled)
        : database_(database), db_(database.connection()), cancelled_(cancelled)
    {
    }

    [[nodiscard]] bool stopped() const { return failed_ || cancelled_; }

    bool run(QSqlQuery& q)
    {
        if (q.exec()) {
            return true;
        }
        database_.report(q.lastError());
        failed_ = true;
        return false;
    }

    [[nodiscard]] QStringList column(const QString& sql, const QVariantList& values = {})
    {
        QStringList out;
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        q.prepare(sql);
        for (const QVariant& v : values) {
            q.addBindValue(v);
        }
        if (run(q)) {
            while (q.next()) {
                out.append(q.value(0).toString());
            }
        }
        return out;
    }

    /// Runs `sql` once per id (its last variable), some at a time, with a
    /// breath in between for whoever else wants to write.
    int perId(const QString& sql, const QVariantList& values, const QStringList& ids)
    {
        int removed = 0;
        for (qsizetype from = 0; from < ids.size() && !stopped(); from += kBatch) {
            if (!db_.transaction()) {
                failed_ = true;
                return removed;
            }
            QSqlQuery q(db_);
            q.prepare(sql);
            int inBatch = 0;
            for (const QString& id : ids.mid(from, kBatch)) {
                for (const QVariant& v : values) {
                    q.addBindValue(v);
                }
                q.addBindValue(id);
                if (!run(q)) {
                    db_.rollback();
                    return removed;
                }
                inBatch += q.numRowsAffected();
            }
            q.finish();
            if (!db_.commit()) {
                db_.rollback();
                failed_ = true;
                return removed;
            }
            removed += inBatch;
            QThread::msleep(2);
        }
        return removed;
    }

private:
    Database& database_;
    QSqlDatabase db_;
    const std::atomic_bool& cancelled_;
    bool failed_ = false;
};

int pruneLists(Pass& pass, const QString& account, const CachePolicy& policy, qint64 now)
{
    int removed = 0;
    const QString removeOne = QStringLiteral(
        "DELETE FROM timeline_entry WHERE account_id = ? AND timeline_key = ? "
        "AND status_server_id = ?");
    for (const QString& key : pass.column(QStringLiteral(
             "SELECT DISTINCT timeline_key FROM timeline_entry WHERE account_id = ?"), {account})) {
        if (pass.stopped()) {
            break;
        }
        const bool home = key == QLatin1String("home");
        const int shown = policy.shown.value(CachePolicy::shownKey(account, key));
        int keep = qMax(home ? policy.homeEntries : policy.otherEntries, shown);
        if (!home && shown == 0) {
            const QStringList newest = pass.column(QStringLiteral(
                "SELECT MAX(s.cached_at) FROM timeline_entry e JOIN status s "
                "ON s.account_id = e.account_id AND s.server_id = e.status_server_id "
                "WHERE e.account_id = ? AND e.timeline_key = ?"), {account, key});
            if (!newest.isEmpty()
                && newest.first().toLongLong() < now - policy.unusedListDays * kDay) {
                keep = 0;
            }
        }
        const QStringList beyond = pass.column(QStringLiteral(
            "SELECT status_server_id FROM timeline_entry WHERE account_id = ? "
            "AND timeline_key = ? ORDER BY position DESC LIMIT -1 OFFSET ?"),
            {account, key, keep});
        // The oldest first: ended half-way, what is left is still one piece.
        removed += pass.perId(removeOne, {account, key},
                              QStringList(beyond.crbegin(), beyond.crend()));
    }
    return removed;
}

int sweepOrphans(Pass& pass, const QString& account, const CachePolicy& policy, qint64 now)
{
    // Kept: what a list, a boost or a quote shows, the person's bookmarks
    // and own posts, and whatever a draft answers or quotes (any id in it).
    const qint64 before = now - policy.orphanDays * kDay;
    const QStringList orphans = pass.column(QStringLiteral(
        "WITH me(id, before) AS (VALUES (?, ?)), "
        "shown AS ("
        " SELECT s.server_id, s.reblog_of_id, s.quote_of_id FROM timeline_entry e "
        "  JOIN status s ON s.account_id = e.account_id AND s.server_id = e.status_server_id "
        "  WHERE e.account_id = (SELECT id FROM me)), "
        "boosted AS ("
        " SELECT server_id, quote_of_id FROM status WHERE account_id = (SELECT id FROM me) "
        "  AND server_id IN (SELECT reblog_of_id FROM shown)), "
        "kept AS ("
        " SELECT server_id AS id FROM shown "
        " UNION SELECT server_id FROM boosted "
        " UNION SELECT quote_of_id FROM shown WHERE quote_of_id IS NOT NULL "
        " UNION SELECT quote_of_id FROM boosted WHERE quote_of_id IS NOT NULL "
        " UNION SELECT in_reply_to_id FROM draft WHERE account_id = (SELECT id FROM me) "
        "  AND in_reply_to_id IS NOT NULL "
        " UNION SELECT CAST(t.atom AS TEXT) FROM draft d, json_tree(d.extra_json) t "
        "  WHERE d.account_id = (SELECT id FROM me) AND json_valid(d.extra_json) AND t.type IN ('text', 'integer')) "
        "SELECT server_id FROM status WHERE account_id = (SELECT id FROM me) AND cached_at < (SELECT before FROM me) "
        " AND bookmarked = 0 "
        " AND COALESCE(json_extract(author_json, '$.id'), '') <> "
        "  COALESCE((SELECT NULLIF(server_account_id, '') FROM account WHERE id = (SELECT id FROM me)), '-') "
        " AND server_id NOT IN (SELECT id FROM kept)"),
        {account, before});
    // Checked again at the moment of removal: a page written since then has
    // renewed the copies it holds.
    return pass.perId(QStringLiteral("DELETE FROM status WHERE account_id = ? AND cached_at < ? "
                                     "AND server_id = ?"),
                      {account, before}, orphans);
}

}  // namespace

MaintenanceReport maintain(Database& database, const CachePolicy& policy,
                           const std::atomic_bool& cancelled)
{
    MaintenanceReport report;
    if (database.isInMemory()) {
        return report;   // every connection would see a database of its own
    }
    {
        Pass pass(database, cancelled);
        const QStringList check = pass.column(QStringLiteral("PRAGMA quick_check(1)"));
        if (!check.isEmpty() && check.first() != QLatin1String("ok")) {
            report.healthy = false;
            database.report(QSqlError(QStringLiteral("quick_check"), check.first(),
                                      QSqlError::StatementError, QStringLiteral("11")));
        }
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (report.healthy) {
            for (const QString& account :
                 pass.column(QStringLiteral("SELECT id FROM account"))) {
                if (pass.stopped()) {
                    break;
                }
                report.entriesRemoved  += pruneLists(pass, account, policy, now);
                report.statusesRemoved += sweepOrphans(pass, account, policy, now);
            }
        }
    }
    database.closeThreadConnection();
    return report;
}

}  // namespace aloha::store
