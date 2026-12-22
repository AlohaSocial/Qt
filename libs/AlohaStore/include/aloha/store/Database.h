// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §3 — one SQLite file, WAL, all accounts in it, account_id on every row.
// A QSqlDatabase is not thread-safe and is never passed between threads: the
// pool hands out connections by thread id and asserts on misuse.

#include <QSqlDatabase>
#include <QSqlError>
#include <QString>

#include <atomic>
#include <functional>
#include <mutex>

namespace aloha::store {

/// A default-constructed QString is *null*, and QSqlQuery binds it as SQL
/// NULL — which a NOT NULL column rejects however generous its DEFAULT is.
/// Every NOT NULL text column is bound through this. It lives here rather
/// than in one repository because the mistake has already been made twice.
[[nodiscard]] inline QString notNull(const QString& s)
{
    return s.isNull() ? QStringLiteral("") : s;
}


/// What is wrong with the file on disk, where something is. Everything but
/// Damaged leaves the file exactly as it was.
enum class StoreProblem {
    None,
    /// The file is not a readable database any more. It is moved aside.
    Damaged,
    /// Written by a newer version of the app. Never touched.
    NewerVersion,
    DiskFull,
    /// No permission, a read-only volume, an I/O error.
    Unavailable,
};

class Database {
public:
    /// The current schema version. Every upgrade is a numbered function
    /// applied inside one transaction, with the version written in the same
    /// transaction so a failure rolls back whole.
    static constexpr int kSchemaVersion = 3;

    explicit Database(QString filePath);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    /// Opens, applies pragmas and migrates. Only a file that SQLite says is
    /// damaged is moved aside and recreated, with the accounts and drafts
    /// that can still be read out of it — 04 §5. A full disk, a missing
    /// permission or a file from a newer version fails, with the reason in
    /// problem(), and leaves the file alone.
    [[nodiscard]] bool open(QString* errorOut = nullptr);
    /// Opens an empty database in memory in place of a file that failed to
    /// open, so the app works for this session. problem() keeps saying why.
    [[nodiscard]] bool openInMemory(QString* errorOut = nullptr);
    void close();
    /// Drops the calling thread's connection. A worker calls it before it
    /// ends: a connection may only be closed by the thread that opened it.
    void closeThreadConnection();

    /// The connection for the calling thread, opened on first use.
    [[nodiscard]] QSqlDatabase connection();

    [[nodiscard]] QString filePath() const { return filePath_; }
    [[nodiscard]] int schemaVersion();
    /// True when open() had to discard a corrupt file. The UI says so in one
    /// sentence; accounts are recovered from the credential store.
    [[nodiscard]] bool wasRecreated() const { return recreated_; }
    /// How many accounts were brought over from the damaged file.
    [[nodiscard]] int salvagedAccounts() const { return salvagedAccounts_; }
    [[nodiscard]] bool isInMemory() const { return filePath_ == QLatin1String(":memory:"); }
    [[nodiscard]] StoreProblem problem() const { return problem_; }

    /// Looks at a failed statement. A damaged file or a full disk is said
    /// once through the handler, and a damaged file is marked so the next
    /// start repairs it. Any thread may call it; so may the handler be.
    void report(const QSqlError&);
    void setProblemHandler(std::function<void(StoreProblem)>);
    /// Marks the file so the next open() moves it aside.
    void markDamaged();

    [[nodiscard]] static StoreProblem classify(const QSqlError&);

    /// Drops every cached timeline, status and notification. Never accounts,
    /// drafts or settings — 04 §5's destructive path, which is the safety net
    /// for every migration that cannot be done cleanly.
    bool clearCachedContent();

    [[nodiscard]] static QString defaultFilePath();

private:
    [[nodiscard]] QString connectionName() const;
    [[nodiscard]] QString damagedMark() const;
    /// Moves the file aside, starts an empty one and carries over what the
    /// old one still gives.
    bool replaceDamagedFile(QString* errorOut);
    void salvage(const QString& from);
    [[nodiscard]] bool applyPragmas(QSqlDatabase&);
    [[nodiscard]] bool migrate(QSqlDatabase&, QSqlError* errorOut);

    QString filePath_;
    QString baseConnectionName_;
    bool recreated_ = false;
    int  salvagedAccounts_ = 0;
    std::atomic<StoreProblem> problem_ = StoreProblem::None;
    std::mutex handlerMutex_;
    std::function<void(StoreProblem)> handler_;
};

}  // namespace aloha::store
