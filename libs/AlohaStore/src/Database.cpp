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

bool exec(QSqlDatabase& db, const QString& sql, QSqlError* errorOut = nullptr)
{
    QSqlQuery query(db);
    if (query.exec(sql)) {
        return true;
    }
    qCWarning(lcStore) << "SQL failed:" << query.lastError().text();
    if (errorOut != nullptr) {
        *errorOut = query.lastError();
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

/// Adds a column a later version brought, unless the table has it already:
/// by presence rather than by version number, so a database that saw only
/// half of an upgrade is completed rather than refused.
bool ensureColumn(QSqlDatabase& db, const QString& table, const QString& column,
                  const QString& declaration, QSqlError* errorOut)
{
    QSqlQuery columns(db);
    if (columns.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
        while (columns.next()) {
            if (columns.value(1).toString() == column) {
                return true;
            }
        }
    }
    columns.finish();
    return exec(db, QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3")
                        .arg(table, column, declaration), errorOut);
}

/// Only the person may read their timeline, drafts and conversations.
void makePrivate(const QString& path)
{
    if (QFile::exists(path)) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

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
                QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                               | QFileDevice::ExeOwner);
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

QString Database::connectionName() const
{
    return QStringLiteral("%1-%2").arg(
        baseConnectionName_,
        QString::number(reinterpret_cast<quintptr>(QThread::currentThreadId()), 16));
}

void Database::closeThreadConnection()
{
    const QString name = connectionName();
    if (QSqlDatabase::contains(name)) {
        QSqlDatabase::database(name, false).close();
        QSqlDatabase::removeDatabase(name);
    }
}

QSqlDatabase Database::connection()
{
    // One connection per thread, named for it. 04 §3 — a QSqlDatabase is
    // never passed between threads.
    const QString name = connectionName();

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

bool Database::migrate(QSqlDatabase& db, QSqlError* errorOut)
{
    if (!db.transaction()) {
        if (errorOut != nullptr) {
            *errorOut = db.lastError();
        }
        return false;
    }
    for (const char* statement : kSchemaV1) {
        if (!exec(db, QString::fromUtf8(statement), errorOut)) {
            db.rollback();
            return false;
        }
    }
    // What only Nextcloud Social says of a post (Status::social). A column
    // more, so an older app reading the file is none the worse for it.
    {
        QSqlQuery columns(db);
        bool hasSocial = false;
        if (columns.exec(QStringLiteral("PRAGMA table_info(status)"))) {
            while (columns.next()) {
                hasSocial = hasSocial || columns.value(1).toString() == QLatin1String("social_json");
            }
        }
        if (!hasSocial
            && !exec(db, QStringLiteral("ALTER TABLE status ADD COLUMN social_json TEXT"), errorOut)) {
            db.rollback();
            return false;
        }
    }
    // Version 2 — the draft keeps what the composer holds beyond the
    // columns above (language, sensitive, a thread's further parts).
    // Version 3 — a post keeps everything its row draws: the event, the
    // app it was written with, how the quoted post stands and the dislikes
    // of a PeerTube video.
    const struct { const char* table; const char* column; const char* declaration; } added[] = {
        {"draft", "extra_json", "TEXT NOT NULL DEFAULT '{}'"},
        {"status", "event_json", "TEXT"},
        {"status", "application_json", "TEXT"},
        {"status", "quote_state", "TEXT NOT NULL DEFAULT ''"},
        {"status", "dislikes_count", "INTEGER"},
    };
    for (const auto& c : added) {
        if (!ensureColumn(db, QString::fromLatin1(c.table), QString::fromLatin1(c.column),
                          QString::fromLatin1(c.declaration), errorOut)) {
            db.rollback();
            return false;
        }
    }
    // The boosts of a post and the lists it stands in, looked up on every
    // deletion and by the sweep of posts nothing shows any more.
    for (const char* index : {
             "CREATE INDEX IF NOT EXISTS status_by_reblog "
             "ON status(account_id, reblog_of_id) WHERE reblog_of_id IS NOT NULL",
             "CREATE INDEX IF NOT EXISTS timeline_by_status "
             "ON timeline_entry(account_id, status_server_id)"}) {
        if (!exec(db, QString::fromLatin1(index), errorOut)) {
            db.rollback();
            return false;
        }
    }
    exec(db, QStringLiteral("UPDATE schema_meta SET version = %1 WHERE version < %1")
                 .arg(kSchemaVersion));
    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM schema_meta"));
    query.exec();
    const bool empty = query.next() && query.value(0).toInt() == 0;
    if (empty) {
        QSqlQuery insert(db);
        insert.prepare(QStringLiteral("INSERT INTO schema_meta (version) VALUES (?)"));
        insert.addBindValue(kSchemaVersion);
        if (!insert.exec()) {
            if (errorOut != nullptr) {
                *errorOut = insert.lastError();
            }
            db.rollback();
            return false;
        }
    }
    // The version is written in the same transaction as the schema it
    // describes, so a failure rolls back whole — 04 §5.
    if (db.commit()) {
        return true;
    }
    if (errorOut != nullptr) {
        *errorOut = db.lastError();
    }
    db.rollback();
    return false;
}

StoreProblem Database::classify(const QSqlError& error)
{
    // The primary result code is the low byte of the extended one.
    switch (error.nativeErrorCode().toInt() & 0xff) {
    case 11:   // SQLITE_CORRUPT
    case 26:   // SQLITE_NOTADB
        return StoreProblem::Damaged;
    case 13:   // SQLITE_FULL
        return StoreProblem::DiskFull;
    case 3:    // SQLITE_PERM
    case 8:    // SQLITE_READONLY
    case 10:   // SQLITE_IOERR
    case 14:   // SQLITE_CANTOPEN
        return StoreProblem::Unavailable;
    default:
        return StoreProblem::None;
    }
}

QString Database::damagedMark() const
{
    return filePath_ + QStringLiteral(".damaged");
}

void Database::markDamaged()
{
    if (!isInMemory()) {
        QFile mark(damagedMark());
        if (!mark.open(QIODevice::WriteOnly)) {
            qCWarning(lcStore) << "could not mark" << filePath_ << "as damaged";
        }
    }
}

void Database::setProblemHandler(std::function<void(StoreProblem)> handler)
{
    const std::scoped_lock lock(handlerMutex_);
    handler_ = std::move(handler);
}

void Database::report(const QSqlError& error)
{
    const StoreProblem found = classify(error);
    if (found == StoreProblem::None || problem_ != StoreProblem::None) {
        return;   // a plain SQL error, or already said
    }
    problem_ = found;
    if (found == StoreProblem::Damaged) {
        markDamaged();
    }
    std::function<void(StoreProblem)> handler;
    {
        const std::scoped_lock lock(handlerMutex_);
        handler = handler_;
    }
    if (handler) {
        handler(found);
    }
}

bool Database::replaceDamagedFile(QString* errorOut)
{
    // 04 §5 — a damaged database is moved aside and recreated. The rule
    // against qFatal in the store is the Apple app's rule against fatalError
    // in the container setup.
    const QString prefix = QFileInfo(filePath_).fileName() + QStringLiteral(".corrupt-");
    QDir dir = QFileInfo(filePath_).absoluteDir();
    for (const QString& old : dir.entryList({prefix + u'*'}, QDir::Files)) {
        dir.remove(old);   // one is enough to look at; they hold private posts
    }
    const QString aside = dir.filePath(prefix + QString::number(QDateTime::currentSecsSinceEpoch()));
    qCWarning(lcStore) << "database damaged:" << filePath_ << "- moving it aside";
    close();   // the connection must be gone before the file moves
    if (!QFile::rename(filePath_, aside)) {
        problem_ = StoreProblem::Unavailable;
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("the damaged database could not be moved aside");
        }
        return false;
    }
    // The write-ahead log belongs to the file that has just been renamed and
    // may hold its newest rows, so it moves along.
    QFile::rename(filePath_ + QStringLiteral("-wal"), aside + QStringLiteral("-wal"));
    QFile::remove(filePath_ + QStringLiteral("-shm"));
    QFile::remove(damagedMark());
    recreated_ = true;

    QSqlDatabase db = connection();
    QSqlError failure = db.lastError();
    if (!db.isOpen() || !migrate(db, &failure)) {
        if (errorOut != nullptr) {
            *errorOut = failure.text();
        }
        const StoreProblem why = classify(failure);
        problem_ = why == StoreProblem::None ? StoreProblem::Unavailable : why;
        return false;
    }
    salvage(aside);
    return true;
}

void Database::salvage(const QString& from)
{
    // The timelines come back from the server. Who is signed in and what was
    // being written do not, so whatever rows are still readable are copied,
    // one by one: a damaged page ends the copy, not the rows before it.
    QSqlDatabase db = connection();
    {
        QSqlQuery attach(db);
        attach.prepare(QStringLiteral("ATTACH DATABASE ? AS damaged"));
        attach.addBindValue(from);
        if (!attach.exec()) {
            return;
        }
    }
    const auto columnsOf = [&db](const QString& schema, const QString& table) {
        QStringList names;
        QSqlQuery q(db);
        if (q.exec(QStringLiteral("PRAGMA %1.table_info(%2)").arg(schema, table))) {
            while (q.next()) {
                names.append(q.value(1).toString());
            }
        }
        return names;
    };
    const auto copy = [&](const QString& table) {
        QStringList shared;
        const QStringList known = columnsOf(QStringLiteral("main"), table);
        for (const QString& column : columnsOf(QStringLiteral("damaged"), table)) {
            if (known.contains(column)) {
                shared.append(column);
            }
        }
        if (shared.isEmpty()) {
            return 0;
        }
        QSqlQuery read(db);
        if (!read.exec(QStringLiteral("SELECT %1 FROM damaged.%2")
                           .arg(shared.join(u','), table))) {
            return 0;
        }
        int copied = 0;
        while (read.next()) {
            QSqlQuery write(db);
            write.prepare(QStringLiteral("INSERT OR IGNORE INTO main.%1 (%2) VALUES (%3)")
                              .arg(table, shared.join(u','),
                                   QStringList(shared.size(), QStringLiteral("?")).join(u',')));
            for (qsizetype i = 0; i < shared.size(); ++i) {
                write.addBindValue(read.value(int(i)));
            }
            copied += write.exec() && write.numRowsAffected() > 0 ? 1 : 0;
        }
        return copied;
    };
    copy(QStringLiteral("account"));
    copy(QStringLiteral("draft"));
    {
        // The pseudo-account for reading without signing in is not one.
        QSqlQuery count(db);
        if (count.exec(QStringLiteral("SELECT COUNT(*) FROM account WHERE handle <> 'public'"))
            && count.next()) {
            salvagedAccounts_ = count.value(0).toInt();
        }
    }
    exec(db, QStringLiteral("DETACH DATABASE damaged"));
}

bool Database::openInMemory(QString* errorOut)
{
    close();
    filePath_ = QStringLiteral(":memory:");
    QSqlDatabase db = connection();
    QSqlError failure = db.lastError();
    if (db.isOpen() && migrate(db, &failure)) {
        return true;
    }
    if (errorOut != nullptr) {
        *errorOut = failure.text();
    }
    return false;
}

bool Database::open(QString* errorOut)
{
    if (!isInMemory()) {
        // Created before SQLite does, so it is never readable by others, not
        // even for a moment. The log and shared-memory files take the
        // database's permissions; ones from an earlier version are corrected.
        QFile file(filePath_);
        if (!file.exists() && file.open(QIODevice::ReadWrite)) {
            file.close();
        }
        for (const char* suffix : {"", "-wal", "-shm"}) {
            makePrivate(filePath_ + QLatin1String(suffix));
        }
        if (QFile::exists(damagedMark())) {
            return replaceDamagedFile(errorOut);
        }
    }
    QSqlDatabase db = connection();
    // SQLite opens lazily: a file that is not a database at all still gives
    // an "open" connection, and only fails on the first statement. The health
    // check is therefore a query, not isOpen().
    QSqlError failure = db.lastError();
    bool healthy = db.isOpen();
    if (healthy) {
        QSqlQuery probe(db);
        healthy = probe.exec(QStringLiteral("SELECT count(*) FROM sqlite_master"));
        failure = probe.lastError();
    }
    if (healthy) {
        if (const int version = schemaVersion(); version > kSchemaVersion) {
            // Another version's columns may mean something this one would
            // break. It is left as it is, for the newer app to open again.
            problem_ = StoreProblem::NewerVersion;
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("the database is version %1, this app knows %2")
                                .arg(version).arg(kSchemaVersion);
            }
            return false;
        }
        if (migrate(db, &failure)) {
            return true;
        }
    }
    const StoreProblem why = classify(failure);
    if (why == StoreProblem::Damaged && !isInMemory()) {
        db = {};
        return replaceDamagedFile(errorOut);
    }
    problem_ = why == StoreProblem::None ? StoreProblem::Unavailable : why;
    if (errorOut != nullptr) {
        *errorOut = failure.text();
    }
    return false;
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
