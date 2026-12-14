// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/store/AccountRepository.h"

#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QTimeZone>

namespace aloha::store {
namespace {

StoredAccount readRow(const QSqlQuery& q)
{
    StoredAccount a;
    a.id           = q.value(0).toString();
    a.instanceHost = q.value(1).toString();
    a.apiBase      = QUrl(q.value(2).toString());
    a.handle       = q.value(3).toString();
    a.displayName  = q.value(4).toString();
    a.avatarUrl    = q.value(5).toString();
    a.serverAccountId = q.value(6).toString();
    a.capabilities = models::ServerCapabilities::fromJson(
        QJsonDocument::fromJson(q.value(7).toString().toUtf8()).object());
    a.needsReauthentication = q.value(8).toBool();
    a.sortIndex    = q.value(9).toInt();
    a.addedAt      = QDateTime::fromSecsSinceEpoch(q.value(10).toLongLong(), QTimeZone::UTC);
    return a;
}

constexpr auto kColumns =
    "id, instance_host, api_base, handle, display_name, avatar_url, "
    "server_account_id, capabilities_json, needs_reauthentication, sort_index, added_at";

}  // namespace

AccountRepository::AccountRepository(Database& db, QObject* parent)
    : QObject(parent), db_(db)
{
}

QList<StoredAccount> AccountRepository::all()
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral("SELECT %1 FROM account WHERE handle <> 'public' "
                             "ORDER BY sort_index, added_at")
                  .arg(QLatin1String(kColumns)));
    q.exec();
    QList<StoredAccount> out;
    while (q.next()) {
        out.append(readRow(q));
    }
    return out;
}

std::optional<StoredAccount> AccountRepository::byId(const QString& id)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral("SELECT %1 FROM account WHERE id = ?")
                  .arg(QLatin1String(kColumns)));
    q.addBindValue(id);
    q.exec();
    return q.next() ? std::optional{readRow(q)} : std::nullopt;
}

std::optional<StoredAccount> AccountRepository::byHandle(const QString& host,
                                                          const QString& handle)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral(
                  "SELECT %1 FROM account WHERE instance_host = ? AND handle = ?")
                  .arg(QLatin1String(kColumns)));
    q.addBindValue(host);
    q.addBindValue(handle);
    q.exec();
    return q.next() ? std::optional{readRow(q)} : std::nullopt;
}

QString AccountRepository::upsert(const StoredAccount& account)
{
    StoredAccount row = account;
    if (row.id.isEmpty()) {
        // The same handle on two servers, and two accounts on one server, are
        // distinct — so identity is a client-generated UUID, never the handle.
        const auto existing = byHandle(row.instanceHost, row.handle);
        row.id = existing ? existing->id
                          : QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral(
        "INSERT INTO account (id, instance_host, api_base, handle, display_name, "
        " avatar_url, server_account_id, capabilities_json, "
        " needs_reauthentication, sort_index, added_at) "
        "VALUES (?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(id) DO UPDATE SET "
        " instance_host=excluded.instance_host, api_base=excluded.api_base, "
        " handle=excluded.handle, display_name=excluded.display_name, "
        " avatar_url=excluded.avatar_url, "
        " server_account_id=excluded.server_account_id, "
        " capabilities_json=excluded.capabilities_json, "
        " needs_reauthentication=excluded.needs_reauthentication"));
    q.addBindValue(row.id);
    q.addBindValue(notNull(row.instanceHost));
    q.addBindValue(notNull(row.apiBase.toString()));
    q.addBindValue(notNull(row.handle));
    q.addBindValue(notNull(row.displayName));
    q.addBindValue(row.avatarUrl);
    q.addBindValue(notNull(row.serverAccountId));
    q.addBindValue(QString::fromUtf8(
        QJsonDocument(row.capabilities.toJson()).toJson(QJsonDocument::Compact)));
    q.addBindValue(row.needsReauthentication);
    q.addBindValue(row.sortIndex);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());

    if (!q.exec()) {
        qWarning("account upsert failed: %s", qPrintable(q.lastError().text()));
        return {};
    }
    Q_EMIT accountsChanged();
    return row.id;
}

bool AccountRepository::setNeedsReauthentication(const QString& id, bool value)
{
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral(
        "UPDATE account SET needs_reauthentication = ? WHERE id = ?"));
    q.addBindValue(value);
    q.addBindValue(id);
    const bool ok = q.exec();
    if (ok) {
        Q_EMIT accountsChanged();
    }
    return ok;
}

bool AccountRepository::remove(const QString& id)
{
    // Every other table carries ON DELETE CASCADE from account(id), so this
    // takes the timelines, statuses, notifications and drafts with it.
    QSqlQuery q(db_.connection());
    q.prepare(QStringLiteral("DELETE FROM account WHERE id = ?"));
    q.addBindValue(id);
    const bool ok = q.exec();
    if (ok) {
        Q_EMIT accountsChanged();
    }
    return ok;
}

}  // namespace aloha::store
