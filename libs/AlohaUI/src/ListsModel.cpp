// SPDX-License-Identifier: MIT
#include "aloha/ui/ListsModel.h"

#include <QJsonArray>
#include <QJsonObject>

namespace aloha::ui {

ListsModel::ListsModel(QObject* parent) : QAbstractListModel(parent) {}

void ListsModel::setClient(network::ApiClient* client)
{
    client_ = client;
    available_ = false;
    clear();
}

int ListsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant ListsModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    switch (role) {
    case IdRole:            return row.id;
    case TitleRole:         return row.title;
    case RepliesPolicyRole: return row.repliesPolicy;
    case ExclusiveRole:     return row.exclusive;
    default:                return {};
    }
}

QHash<int, QByteArray> ListsModel::roleNames() const
{
    return {{IdRole, "listId"},
            {TitleRole, "title"},
            {RepliesPolicyRole, "repliesPolicy"},
            {ExclusiveRole, "exclusive"}};
}

void ListsModel::setState(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT stateChanged();
}

void ListsModel::clear()
{
    // A page on its way for the previous account is dropped.
    ++generation_;
    if (!rows_.isEmpty()) {
        beginResetModel();
        rows_.clear();
        endResetModel();
        Q_EMIT countChanged();
    }
    setState(false, {});
}

void ListsModel::refresh()
{
    if (client_ == nullptr || !client_->hasToken() || loading_) {
        return;
    }
    setState(true, {});
    const int generation = generation_;
    client_->send(network::Endpoint::lists::all())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            if (!r) {
                // 02 §3 — a 404 means this server has no lists, which is not
                // an error to show. Anything else is.
                available_ = false;
                setState(false, r.error().httpStatus == 404
                                    ? QString()
                                    : (r.error().serverMessage.isEmpty()
                                           ? r.error().toString()
                                           : r.error().serverMessage));
                return;
            }
            QList<Row> parsed;
            for (const QJsonValue& value : r->array()) {
                const QJsonObject object = models::readObject(value);
                Row row;
                row.id    = models::readId(object.value(u"id"));
                row.title = models::readString(object.value(u"title"));
                row.repliesPolicy = models::readString(object.value(u"replies_policy"),
                                                       QStringLiteral("list"));
                row.exclusive = models::readBool(object.value(u"exclusive"));
                if (!row.id.isEmpty()) {
                    parsed.append(std::move(row));
                }
            }
            available_ = true;
            beginResetModel();
            rows_ = std::move(parsed);
            endResetModel();
            setState(false, {});
            Q_EMIT countChanged();
        });
}

void ListsModel::create(const QString& title)
{
    const QString trimmed = title.trimmed();
    if (client_ == nullptr || trimmed.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::lists::create(trimmed, QStringLiteral("list"), false))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                return;
            }
            // Re-read rather than appending the response: the server assigns
            // the id and may normalise the title.
            refresh();
        });
}

void ListsModel::rename(int row, const QString& title)
{
    const QString trimmed = title.trimmed();
    if (client_ == nullptr || row < 0 || row >= rows_.size() || trimmed.isEmpty()) {
        return;
    }
    const Row& entry = rows_.at(row);
    client_->send(network::Endpoint::lists::update(entry.id, trimmed,
                                                   entry.repliesPolicy, entry.exclusive))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                return;
            }
            refresh();
        });
}

void ListsModel::remove(int row)
{
    if (client_ == nullptr || row < 0 || row >= rows_.size()) {
        return;
    }
    const QString id = rows_.at(row).id;
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();

    client_->send(network::Endpoint::lists::remove(id))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                refresh();
            }
        });
}

QString ListsModel::listIdAt(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_.at(row).id : QString();
}

QString ListsModel::titleAt(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_.at(row).title : QString();
}

}  // namespace aloha::ui
