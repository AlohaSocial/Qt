// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §6 — one model behind every list of people: followers, following, search
// results, a list's members, blocks, mutes and follow requests. They differ in
// which endpoint fills them and which actions a row offers, not in how a
// person is drawn, and a second implementation of an avatar-name-handle row
// is how the two drift apart.

#include "aloha/html/Parser.h"
#include "aloha/models/Account.h"
#include "aloha/models/Relationship.h"
#include "aloha/network/ApiClient.h"
#include "aloha/ui/RelationshipStore.h"

#include <QAbstractListModel>

namespace aloha::ui {

class AccountListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool exhausted READ exhausted NOTIFY stateChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        DisplayNameRole,
        HandleRole,
        AvatarUrlRole,
        AvatarInitialsRole,
        AvatarHueRole,
        NotePlainRole,
        FollowersCountRole,
        FollowingCountRole,
        StatusesCountRole,
        LockedRole,
        BotRole,
        FollowingRole,
        FollowedByRole,
        RequestedRole,
        BlockingRole,
        MutingRole,
        RelationshipKnownRole,
    };

    explicit AccountListModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setClient(network::ApiClient*);
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    /// True once a short page has come back: there is nothing more to ask for
    /// and the list stops trying at its own end.
    [[nodiscard]] bool exhausted() const { return exhausted_; }

    /// Points the model at an endpoint and loads the first page. Every list
    /// of people is this call with a different endpoint.
    /// G73, G74 — a further page fetched by the caller, appended.
    void appendAccounts(QList<models::Account> accounts);
    void load(const network::Endpoint&);
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void reload();
    void clear();

    /// Accounts already in hand — a search response, a status's mentions —
    /// rather than a route to fetch. Relationships are still resolved.
    void setAccounts(QList<models::Account>);

    /// G64 — takes one person out (an answered follow request) and says
    /// where they were, or -1; `taken` receives them, to put back on failure.
    int takeAccount(const QString& accountId, models::Account* taken = nullptr);
    void insertAccount(int row, const models::Account&);
    /// A list whose rows carry no Follow button (follow requests) skips the
    /// /relationships call for each page.
    void setResolvesRelationships(bool on) { resolvesRelationships_ = on; }

    [[nodiscard]] QString accountIdAt(int row) const;
    Q_INVOKABLE [[nodiscard]] QString handleAt(int row) const;

    /// 05 §6 — optimistic, reconciled against the server's Relationship.
    Q_INVOKABLE void toggleFollow(int row);
    Q_INVOKABLE void toggleBlock(int row);
    Q_INVOKABLE void toggleMute(int row);

Q_SIGNALS:
    void countChanged();
    void stateChanged();
    /// Raised rather than swallowed: a failed follow that silently reverts
    /// looks like a broken button.
    void actionFailed(const QString& reason);

private:
    struct Row {
        models::Account account;
        models::Relationship relationship;
        QString notePlain;
        QString initials;
        int  hue = 0;
        bool relationshipKnown = false;
    };

    void append(QList<models::Account>, const QUrl& next);
    /// 05 §6 — one /relationships call for the whole page, never one per row.
    void resolveRelationships(int fromRow);
    void changeRelationship(int row, const network::Endpoint&, RelationshipStore::Change);
    void updateRelationship(const QString& id);
    void setState(bool loading, const QString& error);
    void touch(int row);
    [[nodiscard]] int indexOfAccount(const QString& id) const;

    network::ApiClient* client_ = nullptr;
    QPointer<RelationshipStore> relationships_;
    network::Endpoint  source_;
    bool hasSource_ = false;
    QUrl nextCursor_;
    QList<Row> rows_;
    QString error_;
    bool loading_ = false;
    bool exhausted_ = false;
    int generation_ = 0;
    bool resolvesRelationships_ = true;
};

}  // namespace aloha::ui
