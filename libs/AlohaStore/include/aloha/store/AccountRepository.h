// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §6 — unlimited accounts, any mix of servers, keyed by a client-generated
// UUID. Every row carries account_id; there is no global timeline table.
// Non-secret metadata lives here; the token lives in the credential store.

#include "aloha/store/Database.h"

#include "aloha/models/ServerCapabilities.h"

#include <QObject>
#include <QUuid>

namespace aloha::store {

struct StoredAccount {
    QString id;                 // client-generated UUID, stable
    QString instanceHost;
    QUrl    apiBase;
    QString handle;             // alice@cloud.example
    QString displayName;
    QString avatarUrl;
    QString serverAccountId;
    models::ServerCapabilities capabilities;
    bool    needsReauthentication = false;
    int     sortIndex = 0;
    /// When this computer first signed in to it. G65 — nothing that happened
    /// before then is raised as a desktop notification.
    QDateTime addedAt;

    [[nodiscard]] bool isValid() const { return !id.isEmpty(); }
};

class AccountRepository : public QObject {
    Q_OBJECT

public:
    explicit AccountRepository(Database&, QObject* parent = nullptr);

    [[nodiscard]] QList<StoredAccount> all();
    [[nodiscard]] std::optional<StoredAccount> byId(const QString& id);
    /// Used to recognise a repeat sign-in to the same identity, so a second
    /// one updates rather than duplicating.
    [[nodiscard]] std::optional<StoredAccount> byHandle(const QString& host,
                                                        const QString& handle);

    QString upsert(const StoredAccount&);
    bool setNeedsReauthentication(const QString& id, bool);
    /// 03 §4 — signing out deletes every local trace: rows, cache, drafts.
    /// The token is revoked and removed separately, by the caller.
    bool remove(const QString& id);

Q_SIGNALS:
    void accountsChanged();

private:
    Database& db_;
};

}  // namespace aloha::store
