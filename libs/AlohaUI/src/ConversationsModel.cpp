// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ConversationsModel.h"

#include "aloha/ui/ReplyGuard.h"

#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/MinuteClock.h"

#include <QJsonArray>
#include <QSet>

namespace aloha::ui {

QString relativeTime(const QDateTime&, const QDateTime&);   // TimelineModel.cpp

ConversationsModel::ConversationsModel(QObject* parent) : QAbstractListModel(parent)
{
    connect(MinuteClock::instance(), &MinuteClock::minute, this, [this] {
        if (!rows_.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TimeAgoRole});
        }
    });
}

void ConversationsModel::setClient(network::ApiClient* client)
{
    client_ = client;
    clear();
}

int ConversationsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int ConversationsModel::unreadCount() const
{
    return static_cast<int>(std::count_if(rows_.cbegin(), rows_.cend(),
                                          [](const Row& r) { return r.unread; }));
}

QVariant ConversationsModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    switch (role) {
    case IdRole: return row.id;
    case ParticipantsRole: {
        QStringList names;
        for (const models::Account& account : row.participants) {
            names.append(account.bestName());
        }
        // A conversation with nobody in it is the server telling us the other
        // participant is gone; naming it rather than drawing a blank row.
        return names.isEmpty() ? tr("Nobody") : names.join(QStringLiteral(", "));
    }
    case ParticipantHandlesRole: {
        QStringList handles;
        for (const models::Account& account : row.participants) {
            handles.append(u'@' + account.acct);
        }
        return handles.join(QStringLiteral(" "));
    }
    case AvatarInitialsRole: return row.initials;
    case AvatarHueRole:      return row.hue;
    case AvatarUrlRole:
        return row.participants.isEmpty() || !row.participants.first().avatar
                   ? QString()
                   : row.participants.first().avatar->toString();
    case LastMessageRole:  return row.excerpt;
    case LastStatusIdRole: return row.lastStatus ? row.lastStatus->id : QString();
    case TimeAgoRole:
        return row.lastStatus && row.lastStatus->createdAt
                   ? relativeTime(*row.lastStatus->createdAt,
                                  QDateTime::currentDateTimeUtc())
                   : QString();
    case UnreadRole: return row.unread;
    default:         return {};
    }
}

QHash<int, QByteArray> ConversationsModel::roleNames() const
{
    return {
        {IdRole, "conversationId"},
        {ParticipantsRole, "participants"},
        {ParticipantHandlesRole, "participantHandles"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {AvatarUrlRole, "avatarUrl"},
        {LastMessageRole, "lastMessage"},
        {LastStatusIdRole, "lastStatusId"},
        {TimeAgoRole, "timeAgo"},
        {UnreadRole, "unread"},
    };
}

void ConversationsModel::setState(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT stateChanged();
}

void ConversationsModel::clear()
{
    // A page on its way for the previous account is dropped.
    ++generation_;
    if (rows_.isEmpty()) {
        setState(false, {});
        return;
    }
    beginResetModel();
    rows_.clear();
    endResetModel();
    setState(false, {});
    Q_EMIT countChanged();
}

void ConversationsModel::refresh()
{
    if (client_ == nullptr || !client_->hasToken() || loading_) {
        return;
    }
    setState(true, {});
    network::Endpoint endpoint = network::Endpoint::timelines::conversations();
    endpoint.paged(40);

    const int generation = generation_;
    client_->send(endpoint).then(this, [this, generation](
                                           const network::Result<network::Response>& r) {
        if (generation != generation_) {
            return;
        }
        if (!r) {
            setState(false, r.error().serverMessage.isEmpty()
                                ? r.error().toString()
                                : r.error().serverMessage);
            return;
        }
        QList<Row> parsed;
        for (const QJsonValue& value : r->array()) {
            const QJsonObject object = models::readObject(value);
            Row row;
            row.id     = models::readId(object.value(u"id"));
            row.unread = models::readBool(object.value(u"unread"));
            row.participants = models::lossyArray<models::Account>(
                models::readArray(object.value(u"accounts")));

            if (const QJsonObject last = models::readObject(object.value(u"last_status"));
                !last.isEmpty()) {
                if (auto status = models::Status::fromJson(last)) {
                    row.lastStatus = std::move(status.value());
                    // Behind a content warning only the warning, as in every list.
                    row.excerpt = row.lastStatus->spoilerText.simplified();
                    if (row.excerpt.isEmpty()) {
                        row.excerpt =
                            html::Parser::parseStatus(*row.lastStatus).plain.simplified();
                    }
                }
            }
            if (!row.participants.isEmpty()) {
                row.initials = avatarInitials(row.participants.first());
                row.hue      = avatarHue(row.participants.first());
            } else {
                row.initials = QStringLiteral("?");
            }
            if (row.id.isEmpty()) {
                continue;   // 04 §2 rule 1 — drop the row, not the page
            }
            parsed.append(std::move(row));
        }

        adopt(std::move(parsed));
        setState(false, {});
        Q_EMIT countChanged();
    });
}

void ConversationsModel::adopt(QList<Row> fresh)
{
    // In place: a poll must not throw the list back to its top, or take the
    // focus from the row somebody is on.
    QSet<QString> staying;
    for (const Row& row : std::as_const(fresh)) {
        staying.insert(row.id);
    }
    for (qsizetype i = rows_.size() - 1; i >= 0; --i) {
        if (!staying.contains(rows_.at(i).id)) {
            beginRemoveRows({}, static_cast<int>(i), static_cast<int>(i));
            rows_.removeAt(i);
            endRemoveRows();
        }
    }
    for (qsizetype to = 0; to < fresh.size(); ++to) {
        qsizetype from = to;
        while (from < rows_.size() && rows_.at(from).id != fresh.at(to).id) {
            ++from;
        }
        const int row = static_cast<int>(to);
        if (from == rows_.size()) {
            beginInsertRows({}, row, row);
            rows_.insert(to, std::move(fresh[to]));
            endInsertRows();
            continue;
        }
        if (from != to) {
            // A new message brings its conversation up.
            beginMoveRows({}, static_cast<int>(from), static_cast<int>(from), {}, row);
            rows_.move(from, to);
            endMoveRows();
        }
        rows_[to] = std::move(fresh[to]);
        Q_EMIT dataChanged(index(row), index(row));
    }
}

void ConversationsModel::markAllRead()
{
    if (client_ == nullptr) {
        return;
    }
    for (int row = 0; row < rows_.size(); ++row) {
        rows_[row].unread = false;
    }
    if (!rows_.isEmpty()) {
        Q_EMIT dataChanged(index(0, 0), index(static_cast<int>(rows_.size()) - 1, 0));
    }
    Q_EMIT countChanged();
    client_->send(network::Endpoint::timelines::markAllConversationsRead())
        .then(this, whileCurrent(generation_, [](const network::Result<network::Response>&) {}));
}

void ConversationsModel::markRead(int row)
{
    if (row < 0 || row >= rows_.size() || client_ == nullptr || !rows_.at(row).unread) {
        return;
    }
    const QString id = rows_.at(row).id;
    rows_[row].unread = false;
    const QModelIndex idx = index(row, 0);
    Q_EMIT dataChanged(idx, idx);
    Q_EMIT countChanged();

    // The row is already marked. A failure means the badge comes back on
    // the next refresh, which is the right outcome — but it is still worth
    // saying, rather than dropping the future on the floor.
    client_->send(network::Endpoint::timelines::markConversationRead(id))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                setState(false, r.error().serverMessage.isEmpty()
                                    ? r.error().toString()
                                    : r.error().serverMessage);
            }
        }));
}

void ConversationsModel::remove(int row)
{
    if (row < 0 || row >= rows_.size() || client_ == nullptr) {
        return;
    }
    const QString id = rows_.at(row).id;
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();

    client_->send(network::Endpoint::timelines::removeConversation(id))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                // Put it back by re-reading rather than by guessing what was
                // there: the list may have moved underneath.
                refresh();
            }
        }));
}

QString ConversationsModel::lastStatusIdAt(int row) const
{
    if (row < 0 || row >= rows_.size() || !rows_.at(row).lastStatus) {
        return {};
    }
    return rows_.at(row).lastStatus->id;
}

QString ConversationsModel::replyHandlesAt(int row) const
{
    if (row < 0 || row >= rows_.size()) {
        return {};
    }
    QStringList handles;
    for (const models::Account& account : rows_.at(row).participants) {
        handles.append(u'@' + account.acct);
    }
    return handles.join(u' ');
}

}  // namespace aloha::ui
