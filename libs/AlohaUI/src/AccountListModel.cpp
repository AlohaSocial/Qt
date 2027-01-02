// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AccountListModel.h"

#include "aloha/ui/ReplyGuard.h"

#include <algorithm>

#include "aloha/ui/AvatarIdentity.h"

#include <QJsonArray>

namespace aloha::ui {

namespace {
constexpr int kPageSize = 40;
}

AccountListModel::AccountListModel(QObject* parent) : QAbstractListModel(parent) {}

void AccountListModel::setClient(network::ApiClient* client)
{
    if (relationships_) disconnect(relationships_.data(), nullptr, this, nullptr);
    client_ = client;
    relationships_ = RelationshipStore::forClient(client);
    if (relationships_) {
        connect(relationships_.data(), &RelationshipStore::changed, this, &AccountListModel::updateRelationship);
    }
    for (const Row& row : std::as_const(rows_)) updateRelationship(row.account.id);
}

void AccountListModel::updateRelationship(const QString& id)
{
    const auto value = relationships_ ? relationships_->value(id) : RelationshipStore::Value{};
    // The same person can appear more than once in cursor pages.
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_[i].account.id != id) continue;
        rows_[i].relationship = value.relationship;
        rows_[i].relationshipKnown = value.known;
        touch(static_cast<int>(i));
    }
}

int AccountListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant AccountListModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    const models::Account& a = row.account;
    switch (role) {
    case IdRole:                 return a.id;
    case DisplayNameRole:        return a.bestName();
    case HandleRole:             return u'@' + a.acct;
    case AvatarUrlRole:          return a.avatar ? a.avatar->toString() : QString();
    case AvatarInitialsRole:     return row.initials;
    case AvatarHueRole:          return row.hue;
    case NotePlainRole:          return row.notePlain;
    case FollowersCountRole:     return a.followersCount;
    case FollowingCountRole:     return a.followingCount;
    case StatusesCountRole:      return a.statusesCount;
    case LockedRole:             return a.locked;
    case BotRole:                return a.bot;
    case FollowingRole:          return row.relationship.following;
    case FollowedByRole:         return row.relationship.followedBy;
    case RequestedRole:          return row.relationship.requested;
    case BlockingRole:           return row.relationship.blocking;
    case MutingRole:             return row.relationship.muting;
    case RelationshipKnownRole:  return row.relationshipKnown;
    default:                     return {};
    }
}

QHash<int, QByteArray> AccountListModel::roleNames() const
{
    return {
        {IdRole, "accountId"},
        {DisplayNameRole, "displayName"},
        {HandleRole, "handle"},
        {AvatarUrlRole, "avatarUrl"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {NotePlainRole, "notePlain"},
        {FollowersCountRole, "followersCount"},
        {FollowingCountRole, "followingCount"},
        {StatusesCountRole, "statusesCount"},
        {LockedRole, "locked"},
        {BotRole, "bot"},
        {FollowingRole, "following"},
        {FollowedByRole, "followedBy"},
        {RequestedRole, "requested"},
        {BlockingRole, "blocking"},
        {MutingRole, "muting"},
        {RelationshipKnownRole, "relationshipKnown"},
    };
}

void AccountListModel::setState(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT stateChanged();
}

void AccountListModel::touch(int row)
{
    const QModelIndex idx = index(row, 0);
    Q_EMIT dataChanged(idx, idx);
}

int AccountListModel::indexOfAccount(const QString& id) const
{
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).account.id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

QString AccountListModel::accountIdAt(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_.at(row).account.id : QString();
}

QString AccountListModel::handleAt(int row) const
{
    return row >= 0 && row < rows_.size() ? u'@' + rows_.at(row).account.acct
                                          : QString();
}

void AccountListModel::clear()
{
    // An answer still on its way belongs to what was cleared: a list
    // switched from likes to boosts must not receive the likes.
    ++generation_;
    beginResetModel();
    rows_.clear();
    endResetModel();
    nextCursor_.clear();
    exhausted_ = false;
    setState(false, {});
    Q_EMIT countChanged();
}

void AccountListModel::load(const network::Endpoint& endpoint)
{
    source_ = endpoint;
    hasSource_ = true;
    clear();
    reload();
}

void AccountListModel::reload()
{
    if (!hasSource_ || client_ == nullptr || loading_) {
        return;
    }
    if (!rows_.isEmpty()) {
        beginResetModel();
        rows_.clear();
        endResetModel();
        Q_EMIT countChanged();
    }
    nextCursor_.clear();
    exhausted_ = false;
    setState(true, {});

    network::Endpoint page = source_;
    page.paged(kPageSize);
    const int generation = generation_;
    client_->send(page).then(this, [this, generation](const network::Result<network::Response>& r) {
        if (generation != generation_) {
            return;
        }
        if (!r) {
            setState(false, r.error().serverMessage.isEmpty() ? r.error().toString()
                                                              : r.error().serverMessage);
            return;
        }
        append(models::lossyArray<models::Account>(r->array()),
               r->link.next.value_or(QUrl{}));
    });
}

void AccountListModel::loadMore()
{
    // 02 §4 — the cursor is followed as a URL, never rebuilt: a server is
    // free to put anything in a Link header and reassembling it from an id
    // is how a list silently repeats its first page forever.
    if (client_ == nullptr || loading_ || exhausted_ || nextCursor_.isEmpty()) {
        return;
    }
    setState(true, {});
    const QUrl cursor = nextCursor_;
    const int generation = generation_;
    client_->get(cursor).then(this, [this, generation](const network::Result<network::Response>& r) {
        if (generation != generation_) {
            return;
        }
        if (!r) {
            setState(false, r.error().serverMessage.isEmpty() ? r.error().toString()
                                                              : r.error().serverMessage);
            return;
        }
        append(models::lossyArray<models::Account>(r->array()),
               r->link.next.value_or(QUrl{}));
    });
}

void AccountListModel::append(QList<models::Account> accounts, const QUrl& next)
{
    nextCursor_ = next;
    // Both conditions matter: a server can send a full page with no Link
    // header, and one can send a short page and a cursor that repeats it.
    exhausted_ = next.isEmpty() || accounts.isEmpty();

    if (accounts.isEmpty()) {
        setState(false, {});
        return;
    }
    const int from = static_cast<int>(rows_.size());
    beginInsertRows({}, from, from + static_cast<int>(accounts.size()) - 1);
    for (models::Account& account : accounts) {
        Row row;
        row.notePlain = html::Parser::parse(account.note).plain;
        row.initials  = avatarInitials(account);
        row.hue       = avatarHue(account);
        row.account   = std::move(account);
        if (relationships_) {
            const auto value = relationships_->value(row.account.id);
            row.relationship = value.relationship;
            row.relationshipKnown = value.known;
        }
        rows_.append(std::move(row));
    }
    endInsertRows();

    setState(false, {});
    Q_EMIT countChanged();
    resolveRelationships(from);
}

void AccountListModel::setAccounts(QList<models::Account> accounts)
{
    hasSource_ = false;
    beginResetModel();
    rows_.clear();
    endResetModel();
    nextCursor_.clear();
    exhausted_ = true;
    append(std::move(accounts), {});
}

void AccountListModel::appendAccounts(QList<models::Account> accounts)
{
    append(std::move(accounts), {});
}

int AccountListModel::takeAccount(const QString& accountId, models::Account* taken)
{
    const int row = indexOfAccount(accountId);
    if (row < 0) {
        return -1;
    }
    if (taken != nullptr) {
        *taken = rows_.at(row).account;
    }
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
    return row;
}

void AccountListModel::insertAccount(int row, const models::Account& account)
{
    if (indexOfAccount(account.id) >= 0) {
        return;
    }
    row = std::clamp(row, 0, static_cast<int>(rows_.size()));
    Row r;
    r.notePlain = html::Parser::parse(account.note).plain;
    r.initials  = avatarInitials(account);
    r.hue       = avatarHue(account);
    r.account   = account;
    if (relationships_) {
        const auto value = relationships_->value(account.id);
        r.relationship = value.relationship;
        r.relationshipKnown = value.known;
    }
    beginInsertRows({}, row, row);
    rows_.insert(row, std::move(r));
    endInsertRows();
    Q_EMIT countChanged();
}

void AccountListModel::resolveRelationships(int fromRow)
{
    if (!resolvesRelationships_) {
        return;
    }
    if (client_ == nullptr || !client_->hasToken() || fromRow >= rows_.size()) {
        return;
    }
    QStringList ids;
    for (qsizetype i = fromRow; i < rows_.size(); ++i) {
        ids.append(rows_.at(i).account.id);
    }
    if (ids.isEmpty()) {
        return;
    }
    if (!relationships_) return;
    // One call for the page; a snapshot protects newer cross-pane changes.
    const auto store = relationships_;
    const quint64 snapshot = store->snapshot();
    client_->send(network::Endpoint::accounts::relationships(ids))
        .then(store.data(), [store, snapshot, ids](const network::Result<network::Response>& r) {
            if (!r || !store) return;
            for (const models::Relationship& relationship :
                 models::lossyArray<models::Relationship>(r->array())) {
                if (ids.contains(relationship.id)) store->acceptRead(relationship, snapshot);
            }
        });
}

// ---- Actions. 05 §6 — optimistic, reconciled. -----------------------------

void AccountListModel::changeRelationship(int row, const network::Endpoint& endpoint,
                                          RelationshipStore::Change change)
{
    if (!relationships_ || row < 0 || row >= rows_.size()) return;
    const QString id = rows_[row].account.id;
    relationships_->mutate(id, endpoint, std::move(change), this,
        [this](const network::Result<network::Response>& r) {
            if (!r) Q_EMIT actionFailed(r.error().serverMessage.isEmpty()
                                        ? r.error().toString() : r.error().serverMessage);
        });
}

void AccountListModel::toggleFollow(int row)
{
    if (row < 0 || row >= rows_.size() || !relationships_) return;
    const QString id = rows_[row].account.id;
    const auto& relationship = rows_[row].relationship;
    const bool wasFollowing = relationship.following || relationship.requested;
    const bool locked = rows_[row].account.locked;
    const auto endpoint = wasFollowing ? network::Endpoint::accounts::unfollow(id)
                                       : network::Endpoint::accounts::follow(id, true, false);
    changeRelationship(row, endpoint, [wasFollowing, locked](models::Relationship& r) {
        if (wasFollowing) {
            r.following = false;
            r.requested = false;
            r.notifying = false;
        } else if (locked) {
            r.requested = true;
        } else {
            r.following = true;
        }
    });
}

void AccountListModel::toggleBlock(int row)
{
    if (row < 0 || row >= rows_.size() || !relationships_) return;
    const bool nowOn = !rows_[row].relationship.blocking;
    changeRelationship(row, network::Endpoint::accounts::block(rows_[row].account.id, nowOn),
        [nowOn](models::Relationship& r) {
            r.blocking = nowOn;
            if (nowOn) {
                r.following = false;
                r.followedBy = false;
                r.requested = false;
                r.notifying = false;
            }
        });
}

void AccountListModel::toggleMute(int row)
{
    if (row < 0 || row >= rows_.size() || !relationships_) return;
    const QString id = rows_[row].account.id;
    const bool nowOn = !rows_[row].relationship.muting;
    const auto endpoint = nowOn ? network::Endpoint::accounts::mute(id, true, 0)
                                : network::Endpoint::accounts::unmute(id);
    changeRelationship(row, endpoint, [nowOn](models::Relationship& r) { r.muting = nowOn; });
}

}  // namespace aloha::ui
