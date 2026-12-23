// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 §5, G47 — drafts and the outbox. A draft is a post not yet sent: kept
// while it is written (autosave), kept when the composer closes, and kept
// with queued_for_send set when it could not reach the server, so it is sent
// as soon as the network is back — with the idempotency key it was first
// sent with, so a post that did arrive is not posted twice.

#include "aloha/store/Database.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

namespace aloha::store {

struct Draft {
    QString id;
    QString accountId;
    QString body;
    QString spoilerText;
    QString visibility = QStringLiteral("public");
    QString inReplyToId;
    /// [{id, url, description, focus}] — media already uploaded.
    QString mediaJson = QStringLiteral("[]");
    /// {options: [], multiple, expires_in} or empty.
    QString pollJson;
    QDateTime scheduledAt;
    QString idempotencyKey;
    bool queuedForSend = false;
    QDateTime updatedAt;
    /// Everything else the composer holds: language, sensitive, the thread's
    /// further parts, the reply's handle and excerpt.
    QJsonObject extra;
};

class DraftRepository : public QObject {
    Q_OBJECT
public:
    explicit DraftRepository(Database&, QObject* parent = nullptr);

    /// Inserts or replaces by id; stamps updatedAt.
    bool save(Draft draft);
    bool remove(const QString& id);
    /// A draft as another device left it, with the time it was changed there,
    /// in place of the one last seen here: `expected` is that one's updatedAt,
    /// invalid for none. False, and nothing done, when it changed meanwhile.
    bool saveSynced(const Draft& draft, const QDateTime& expected);
    bool removeSynced(const QString& id, const QDateTime& expected);
    [[nodiscard]] std::optional<Draft> get(const QString& id) const;
    /// Newest first.
    [[nodiscard]] QList<Draft> drafts(const QString& accountId) const;
    /// Only those waiting to be sent, oldest first.
    [[nodiscard]] QList<Draft> outbox(const QString& accountId) const;
    /// The media of every draft of every account, as mediaJson.
    [[nodiscard]] QStringList mediaOfAll() const;
    /// The accounts something waits for.
    [[nodiscard]] QStringList outboxAccounts() const;

Q_SIGNALS:
    void changed(const QString& accountId);

private:
    [[nodiscard]] bool isStill(const QString& id, const QDateTime& expected) const;
    bool write(const Draft& draft);
    [[nodiscard]] QList<Draft> query(const QString& accountId, bool queuedOnly) const;
    Database& db_;
};

}  // namespace aloha::store
