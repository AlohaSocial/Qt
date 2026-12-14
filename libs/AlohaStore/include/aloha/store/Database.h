// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §3 — one SQLite file, WAL, all accounts in it, account_id on every row.
// A QSqlDatabase is not thread-safe and is never passed between threads: the
// pool hands out connections by thread id and asserts on misuse.

#include <QSqlDatabase>
#include <QString>

namespace aloha::store {

/// A default-constructed QString is *null*, and QSqlQuery binds it as SQL
/// NULL — which a NOT NULL column rejects however generous its DEFAULT is.
/// Every NOT NULL text column is bound through this. It lives here rather
/// than in one repository because the mistake has already been made twice.
[[nodiscard]] inline QString notNull(const QString& s)
{
    return s.isNull() ? QStringLiteral("") : s;
}


class Database {
public:
    /// The current schema version. Every upgrade is a numbered function
    /// applied inside one transaction, with the version written in the same
    /// transaction so a failure rolls back whole.
    static constexpr int kSchemaVersion = 2;

    explicit Database(QString filePath);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    /// Opens, applies pragmas and migrates. A database that cannot be opened
    /// at all is moved aside and recreated empty rather than aborting — 04 §5.
    [[nodiscard]] bool open(QString* errorOut = nullptr);
    void close();

    /// The connection for the calling thread, opened on first use.
    [[nodiscard]] QSqlDatabase connection();

    [[nodiscard]] QString filePath() const { return filePath_; }
    [[nodiscard]] int schemaVersion();
    /// True when open() had to discard a corrupt file. The UI says so in one
    /// sentence; accounts are recovered from the credential store.
    [[nodiscard]] bool wasRecreated() const { return recreated_; }

    /// Drops every cached timeline, status and notification. Never accounts,
    /// drafts or settings — 04 §5's destructive path, which is the safety net
    /// for every migration that cannot be done cleanly.
    bool clearCachedContent();

    [[nodiscard]] static QString defaultFilePath();

private:
    [[nodiscard]] bool applyPragmas(QSqlDatabase&);
    [[nodiscard]] bool migrate(QSqlDatabase&, QString* errorOut);

    QString filePath_;
    QString baseConnectionName_;
    bool recreated_ = false;
};

}  // namespace aloha::store
