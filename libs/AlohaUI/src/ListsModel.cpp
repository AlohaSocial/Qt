// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ListsModel.h"

#include "aloha/ui/ReplyGuard.h"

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
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                return;
            }
            // Re-read rather than appending the response: the server assigns
            // the id and may normalise the title.
            refresh();
        }));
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
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                return;
            }
            refresh();
        }));
}

void ListsModel::update(int row, const QString& title, const QString& repliesPolicy,
                        bool exclusive)
{
    const QString trimmed = title.trimmed();
    if (client_ == nullptr || row < 0 || row >= rows_.size() || trimmed.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::lists::update(rows_.at(row).id, trimmed, repliesPolicy,
                                                   exclusive))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
            }
            refresh();
        }));
}

void ListsModel::loadMembers(const QString& listId)
{
    membersOf_ = listId;
    members_.setClient(client_);
    members_.load(network::Endpoint::lists::accounts(listId));
}

void ListsModel::addMember(const QString& listId, const QString& accountId)
{
    setMember(listId, accountId, true);
}

void ListsModel::removeMember(const QString& listId, const QString& accountId)
{
    setMember(listId, accountId, false);
}

void ListsModel::setMember(const QString& listId, const QString& accountId, bool member)
{
    if (client_ == nullptr || listId.isEmpty() || accountId.isEmpty()) {
        return;
    }
    const auto endpoint = member ? network::Endpoint::lists::addAccounts(listId, {accountId})
                                 : network::Endpoint::lists::removeAccounts(listId, {accountId});
    client_->send(endpoint).then(this, whileCurrent(generation_, [this, listId, member](const network::Result<network::Response>& r) {
        if (!r) {
            // Mastodon lists only people the reader follows.
            Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                            : r.error().serverMessage);
        } else if (member && !membership_.contains(listId)) {
            membership_.append(listId);
        } else if (!member) {
            membership_.removeAll(listId);
        }
        Q_EMIT membershipChanged();
        if (listId == membersOf_) {
            members_.reload();
        }
    }));
}

void ListsModel::searchFollowing(const QString& query)
{
    if (client_ == nullptr || query.trimmed().isEmpty()) {
        memberSearch_.clear();
        Q_EMIT memberSearchChanged();
        return;
    }
    client_->send(network::Endpoint::accounts::searchFollowing(query.trimmed(), 8))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            memberSearch_.clear();
            if (r) {
                for (const QJsonValue& v : r->array()) {
                    const QJsonObject a = v.toObject();
                    memberSearch_.append(QVariantMap{
                        {QStringLiteral("id"), a.value(u"id").toString()},
                        {QStringLiteral("name"), a.value(u"display_name").toString().isEmpty()
                                                     ? a.value(u"username").toString()
                                                     : a.value(u"display_name").toString()},
                        {QStringLiteral("handle"), u'@' + a.value(u"acct").toString()},
                        {QStringLiteral("avatar"), a.value(u"avatar_static").toString()}});
                }
            }
            Q_EMIT memberSearchChanged();
        }));
}

void ListsModel::loadMembership(const QString& accountId)
{
    membership_.clear();
    Q_EMIT membershipChanged();
    if (client_ == nullptr || accountId.isEmpty()) {
        return;
    }
    if (rows_.isEmpty()) {
        refresh();
    }
    client_->send(network::Endpoint::accounts::lists(accountId))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            membership_.clear();
            if (r) {
                for (const QJsonValue& v : r->array()) {
                    membership_.append(v.toObject().value(u"id").toString());
                }
            }
            Q_EMIT membershipChanged();
        }));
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
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                refresh();
            }
        }));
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
