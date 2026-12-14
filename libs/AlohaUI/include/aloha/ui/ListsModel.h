// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §10 — lists. A list is a timeline the person built, so the model here is
// only the catalogue: opening one hands its id to EndpointFeed, which pages it
// like any other timeline.

#include "aloha/network/ApiClient.h"

#include "aloha/ui/AccountListModel.h"

#include <QAbstractListModel>

namespace aloha::ui {

class ListsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    /// 02 §3 — absent on a server without the routes, and the sidebar entry
    /// is hidden rather than shown empty.
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    /// G76 — the members of the list being edited.
    Q_PROPERTY(AccountListModel* members READ members CONSTANT)
    /// G76 — people the reader follows matching the member search.
    Q_PROPERTY(QVariantList memberSearch READ memberSearch NOTIFY memberSearchChanged)
    /// G76 — the ids of the lists the account in loadMembership() is on.
    Q_PROPERTY(QStringList membership READ membership NOTIFY membershipChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        RepliesPolicyRole,
        ExclusiveRole,
    };

    explicit ListsModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setClient(network::ApiClient*);
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool available() const { return available_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void create(const QString& title);
    Q_INVOKABLE void rename(int row, const QString& title);
    /// G76 — title, whose replies show ("followed", "list", "none") and
    /// whether members' posts leave My Feed.
    Q_INVOKABLE void update(int row, const QString& title, const QString& repliesPolicy,
                            bool exclusive);
    [[nodiscard]] AccountListModel* members() { return &members_; }
    Q_INVOKABLE void loadMembers(const QString& listId);
    Q_INVOKABLE void addMember(const QString& listId, const QString& accountId);
    Q_INVOKABLE void removeMember(const QString& listId, const QString& accountId);
    [[nodiscard]] QVariantList memberSearch() const { return memberSearch_; }
    Q_INVOKABLE void searchFollowing(const QString& query);
    [[nodiscard]] QStringList membership() const { return membership_; }
    Q_INVOKABLE void loadMembership(const QString& accountId);
    /// Adds or removes the account from the list, and keeps membership in step.
    Q_INVOKABLE void setMember(const QString& listId, const QString& accountId, bool member);
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE [[nodiscard]] QString listIdAt(int row) const;
    Q_INVOKABLE [[nodiscard]] QString titleAt(int row) const;
    void clear();

Q_SIGNALS:
    void countChanged();
    void stateChanged();
    void failed(const QString& reason);
    void memberSearchChanged();
    void membershipChanged();

private:
    struct Row {
        QString id;
        QString title;
        QString repliesPolicy;
        bool exclusive = false;
    };

    void setState(bool loading, const QString& error);

    network::ApiClient* client_ = nullptr;
    QList<Row> rows_;
    AccountListModel members_;
    QString membersOf_;
    QVariantList memberSearch_;
    QStringList membership_;
    QString error_;
    bool loading_ = false;
    bool available_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
