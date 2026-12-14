// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/store/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>

Q_LOGGING_CATEGORY(lcStore, "aloha.store")

namespace aloha::store {
namespace {

bool exec(QSqlDatabase& db, const QString& sql, QString* errorOut = nullptr)
{
    QSqlQuery query(db);
    if (query.exec(sql)) {
        return true;
    }
    const QString message = query.lastError().text();
    qCWarning(lcStore) << "SQL failed:" << message;
    if (errorOut != nullptr) {
        *errorOut = message;
    }
    return false;
}

/// Version 1. Every column here is 04 §3's schema; the JSON blob columns each
/// carry a "_v" key so a blob whose version the app does not understand is
/// discarded and refetched rather than crashed on.
const char* const kSchemaV1[] = {
    R"(CREATE TABLE IF NOT EXISTS schema_meta (version INTEGER NOT NULL))",

    R"(CREATE TABLE IF NOT EXISTS account (
        id                     TEXT PRIMARY KEY,
        instance_host          TEXT NOT NULL,
        api_base               TEXT NOT NULL,
        handle                 TEXT NOT NULL,
        display_name           TEXT NOT NULL DEFAULT '',
        avatar_url             TEXT,
        header_url             TEXT,
        server_account_id      TEXT NOT NULL DEFAULT '',
        capabilities_json      TEXT NOT NULL DEFAULT '{}',
        settings_json          TEXT NOT NULL DEFAULT '{}',
        needs_reauthentication INTEGER NOT NULL DEFAULT 0,
        sort_index             INTEGER NOT NULL DEFAULT 0,
        added_at               INTEGER NOT NULL))",

    R"(CREATE TABLE IF NOT EXISTS status (
        account_id        TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        server_id         TEXT NOT NULL,
        uri               TEXT NOT NULL DEFAULT '',
        url               TEXT,
        created_at        INTEGER NOT NULL DEFAULT 0,
        edited_at         INTEGER,
        content           TEXT NOT NULL DEFAULT '',
        plain_text        TEXT NOT NULL DEFAULT '',
        spoiler_text      TEXT NOT NULL DEFAULT '',
        visibility        TEXT NOT NULL DEFAULT '',
        sensitive         INTEGER NOT NULL DEFAULT 0,
        language          TEXT,
        replies_count     INTEGER NOT NULL DEFAULT 0,
        reblogs_count     INTEGER NOT NULL DEFAULT 0,
        favourites_count  INTEGER NOT NULL DEFAULT 0,
        favourited        INTEGER NOT NULL DEFAULT 0,
        reblogged         INTEGER NOT NULL DEFAULT 0,
        bookmarked        INTEGER NOT NULL DEFAULT 0,
        pinned            INTEGER NOT NULL DEFAULT 0,
        muted             INTEGER NOT NULL DEFAULT 0,
        in_reply_to_id    TEXT,
        in_reply_to_account_id TEXT,
        reblog_of_id      TEXT,
        quote_of_id       TEXT,
        author_json       TEXT NOT NULL DEFAULT '{}',
        attachments_json  TEXT,
        mentions_json     TEXT,
        tags_json         TEXT,
        emojis_json       TEXT,
        card_json         TEXT,
        poll_json         TEXT,
        reactions_json    TEXT,
        content_kind      TEXT NOT NULL DEFAULT 'text',
        primary_media_aspect   REAL,
        primary_media_duration REAL,
        cached_at         INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (account_id, server_id)) WITHOUT ROWID)",

    R"(CREATE INDEX IF NOT EXISTS status_by_time
        ON status(account_id, created_at DESC))",

    R"(CREATE TABLE IF NOT EXISTS timeline_entry (
        account_id       TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        timeline_key     TEXT NOT NULL,
        status_server_id TEXT NOT NULL,
        position         INTEGER NOT NULL,
        inserted_at      INTEGER NOT NULL DEFAULT 0,
        is_gap_marker    INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (account_id, timeline_key, status_server_id)) WITHOUT ROWID)",

    R"(CREATE INDEX IF NOT EXISTS timeline_order
        ON timeline_entry(account_id, timeline_key, position DESC))",

    R"(CREATE TABLE IF NOT EXISTS notification (
        account_id       TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        server_id        TEXT NOT NULL,
        is_group         INTEGER NOT NULL DEFAULT 0,
        kind             TEXT NOT NULL DEFAULT '',
        created_at       INTEGER NOT NULL DEFAULT 0,
        group_count      INTEGER NOT NULL DEFAULT 1,
        sample_accounts_json TEXT NOT NULL DEFAULT '[]',
        status_server_id TEXT,
        dismissed        INTEGER NOT NULL DEFAULT 0,
        seen             INTEGER NOT NULL DEFAULT 0,
        raised_locally   INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (account_id, server_id)) WITHOUT ROWID)",

    R"(CREATE TABLE IF NOT EXISTS marker (
        account_id   TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        timeline     TEXT NOT NULL,
        last_read_id TEXT NOT NULL DEFAULT '',
        version      INTEGER NOT NULL DEFAULT 0,
        updated_at   INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (account_id, timeline)) WITHOUT ROWID)",

    R"(CREATE TABLE IF NOT EXISTS draft (
        id               TEXT PRIMARY KEY,
        account_id       TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        body             TEXT NOT NULL DEFAULT '',
        spoiler_text     TEXT NOT NULL DEFAULT '',
        visibility       TEXT NOT NULL DEFAULT 'public',
        in_reply_to_id   TEXT,
        media_json       TEXT NOT NULL DEFAULT '[]',
        poll_json        TEXT,
        scheduled_at     INTEGER,
        idempotency_key  TEXT NOT NULL DEFAULT '',
        queued_for_send  INTEGER NOT NULL DEFAULT 0,
        updated_at       INTEGER NOT NULL DEFAULT 0))",

    R"(CREATE TABLE IF NOT EXISTS watch_position (
        account_id  TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        status_id   TEXT NOT NULL,
        position    REAL NOT NULL DEFAULT 0,
        duration    REAL NOT NULL DEFAULT 0,
        updated_at  INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (account_id, status_id)) WITHOUT ROWID)",

    R"(CREATE TABLE IF NOT EXISTS filter_v2 (
        account_id   TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
        id           TEXT NOT NULL,
        payload_json TEXT NOT NULL DEFAULT '{}',
        expires_at   INTEGER,
        PRIMARY KEY (account_id, id)) WITHOUT ROWID)",
};

}  // namespace

QString Database::defaultFilePath()
{
    // AppDataLocation is right on every normal install. It can still be
    // unwritable — a sandboxed or managed session, a read-only home — and an
    // app that cannot cache must still run, so a writable fallback is tried
    // before giving up. 04 §5: the cache is disposable.
    const QStringList candidates{
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation),
        QDir::tempPath() + QStringLiteral("/aloha-social"),
    };
    for (const QString& dir : candidates) {
        if (dir.isEmpty()) {
            continue;
        }
        if (QDir().mkpath(dir)) {
            QFileInfo info(dir);
            if (info.isWritable()) {
                if (dir != candidates.first()) {
                    qCWarning(lcStore)
                        << "AppDataLocation unusable; caching in" << dir;
                }
                return dir + QStringLiteral("/aloha-social.sqlite");
            }
        }
    }
    // Nothing is writable. An in-memory database keeps the app working for
    // this session; nothing survives a restart, and the UI says so.
    qCWarning(lcStore) << "no writable location; cache is memory-only";
    return QStringLiteral(":memory:");
}

Database::Database(QString filePath)
    : filePath_(std::move(filePath)),
      baseConnectionName_(QStringLiteral("aloha-%1").arg(
          QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

Database::~Database()
{
    close();
}

QSqlDatabase Database::connection()
{
    // One connection per thread, named for it. 04 §3 — a QSqlDatabase is
    // never passed between threads.
    const QString name = QStringLiteral("%1-%2").arg(
        baseConnectionName_,
        QString::number(reinterpret_cast<quintptr>(QThread::currentThreadId()), 16));

    if (QSqlDatabase::contains(name)) {
        return QSqlDatabase::database(name);
    }
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(filePath_);
    if (db.open()) {
        // A pragma that will not apply is worth a line in the log and is not
        // worth refusing the connection over: the cache still works without
        // WAL, just more slowly under contention.
        if (!applyPragmas(db)) {
            qCWarning(lcStore) << "pragmas not applied on" << name;
        }
    }
    return db;
}

bool Database::applyPragmas(QSqlDatabase& db)
{
    // 04 §3 — WAL makes FULL unnecessary for a cache, and busy_timeout is
    // what keeps a background sweep from failing a UI read.
    const char* const pragmas[] = {
        "PRAGMA journal_mode = WAL",
        "PRAGMA synchronous  = NORMAL",
        "PRAGMA foreign_keys = ON",
        "PRAGMA busy_timeout = 5000",
        "PRAGMA temp_store   = MEMORY",
    };
    bool ok = true;
    for (const char* p : pragmas) {
        ok = exec(db, QString::fromLatin1(p)) && ok;
    }
    return ok;
}

int Database::schemaVersion()
{
    QSqlDatabase db = connection();
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT version FROM schema_meta LIMIT 1"))) {
        return 0;
    }
    return query.next() ? query.value(0).toInt() : 0;
}

bool Database::migrate(QSqlDatabase& db, QString* errorOut)
{
    if (!db.transaction()) {
        if (errorOut != nullptr) {
            *errorOut = db.lastError().text();
        }
        return false;
    }
    for (const char* statement : kSchemaV1) {
        if (!exec(db, QString::fromUtf8(statement), errorOut)) {
            db.rollback();
            return false;
        }
    }
    // Version 2 — the draft keeps what the composer holds beyond the
    // columns above (language, sensitive, a thread's further parts).
    {
        QSqlQuery columns(db);
        bool hasExtra = false;
        if (columns.exec(QStringLiteral("PRAGMA table_info(draft)"))) {
            while (columns.next()) {
                hasExtra = hasExtra || columns.value(1).toString() == QLatin1String("extra_json");
            }
        }
        if (!hasExtra
            && !exec(db, QStringLiteral("ALTER TABLE draft ADD COLUMN extra_json TEXT NOT NULL DEFAULT '{}'"),
                     errorOut)) {
            db.rollback();
            return false;
        }
        exec(db, QStringLiteral("UPDATE schema_meta SET version = %1 WHERE version < %1")
                     .arg(kSchemaVersion));
    }
    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM schema_meta"));
    query.exec();
    const bool empty = query.next() && query.value(0).toInt() == 0;
    if (empty) {
        QSqlQuery insert(db);
        insert.prepare(QStringLiteral("INSERT INTO schema_meta (version) VALUES (?)"));
        insert.addBindValue(kSchemaVersion);
        if (!insert.exec()) {
            db.rollback();
            return false;
        }
    }
    // The version is written in the same transaction as the schema it
    // describes, so a failure rolls back whole — 04 §5.
    return db.commit();
}

bool Database::open(QString* errorOut)
{
    QSqlDatabase db = connection();
    // SQLite opens lazily: a file that is not a database at all still gives
    // an "open" connection, and only fails on the first statement. The health
    // check is therefore a query, not isOpen().
    bool healthy = db.isOpen();
    if (healthy) {
        QSqlQuery probe(db);
        healthy = probe.exec(QStringLiteral("SELECT count(*) FROM sqlite_master"));
    }
    if (!healthy) {
        // 04 §5 — a database that fails to open at all is moved aside and
        // recreated empty. Accounts are recovered from the credential store,
        // which holds the tokens. The rule against qFatal in the store is
        // the Apple app's rule against fatalError in the container setup.
        const QString aside =
            filePath_ + QStringLiteral(".corrupt-")
            + QString::number(QDateTime::currentSecsSinceEpoch());
        qCWarning(lcStore) << "could not open" << filePath_ << "- moving aside";
        close();   // the connection must be gone before the file moves
        QFile::rename(filePath_, aside);
        // SQLite leaves these beside the database and they refer to the file
        // that has just been renamed.
        QFile::remove(filePath_ + QStringLiteral("-wal"));
        QFile::remove(filePath_ + QStringLiteral("-shm"));
        recreated_ = true;
        db = connection();
        if (!db.isOpen()) {
            if (errorOut != nullptr) {
                *errorOut = db.lastError().text();
            }
            return false;
        }
    }
    return migrate(db, errorOut);
}

bool Database::clearCachedContent()
{
    QSqlDatabase db = connection();
    if (!db.transaction()) {
        return false;
    }
    // Never accounts, drafts or settings.
    for (const char* table : {"timeline_entry", "status", "notification",
                              "watch_position", "filter_v2"}) {
        if (!exec(db, QStringLiteral("DELETE FROM %1").arg(QLatin1String(table)))) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

void Database::close()
{
    const QStringList names = QSqlDatabase::connectionNames();
    for (const QString& name : names) {
        if (name.startsWith(baseConnectionName_)) {
            {
                QSqlDatabase db = QSqlDatabase::database(name, false);
                if (db.isOpen()) {
                    db.close();
                }
            }
            QSqlDatabase::removeDatabase(name);
        }
    }
}

}  // namespace aloha::store
