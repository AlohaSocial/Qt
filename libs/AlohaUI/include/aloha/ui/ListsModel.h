// SPDX-License-Identifier: MIT
#pragma once

// 05 §10 — lists. A list is a timeline the person built, so the model here is
// only the catalogue: opening one hands its id to EndpointFeed, which pages it
// like any other timeline.

#include "aloha/network/ApiClient.h"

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
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE [[nodiscard]] QString listIdAt(int row) const;
    Q_INVOKABLE [[nodiscard]] QString titleAt(int row) const;
    void clear();

Q_SIGNALS:
    void countChanged();
    void stateChanged();
    void failed(const QString& reason);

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
    QString error_;
    bool loading_ = false;
    bool available_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
