// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §12 — the direct-message inbox. A conversation is not a status: it has
// participants, an unread flag and a last message, and the list is ordered by
// that message rather than by the conversation's own id.
//
// One wording rule, and it matters: these are **not** encrypted, and a client
// that draws them like a messaging app implies they are. The pane says so.

#include "aloha/html/Parser.h"
#include "aloha/models/Status.h"
#include "aloha/network/ApiClient.h"

#include <QAbstractListModel>

namespace aloha::ui {

class ConversationsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        ParticipantsRole,
        ParticipantHandlesRole,
        AvatarInitialsRole,
        AvatarHueRole,
        AvatarUrlRole,
        LastMessageRole,
        LastStatusIdRole,
        TimeAgoRole,
        UnreadRole,
    };

    explicit ConversationsModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setClient(network::ApiClient*);
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] int unreadCount() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void markRead(int row);
    Q_INVOKABLE void remove(int row);
    /// G70 — every conversation read, here and on the server.
    Q_INVOKABLE void markAllRead();
    Q_INVOKABLE [[nodiscard]] QString lastStatusIdAt(int row) const;
    /// The handles to pre-fill a reply with, so replying to a group
    /// conversation does not silently drop half the participants.
    Q_INVOKABLE [[nodiscard]] QString replyHandlesAt(int row) const;
    /// The request under way will not be answered (the computer slept).
    void giveUp() { ++generation_; loading_ = false; }
    void clear();

Q_SIGNALS:
    void countChanged();
    void stateChanged();

private:
    struct Row {
        QString id;
        QList<models::Account> participants;
        std::optional<models::Status> lastStatus;
        QString excerpt;
        QString initials;
        int  hue = 0;
        bool unread = false;
    };

    void setState(bool loading, const QString& error);

    network::ApiClient* client_ = nullptr;
    void adopt(QList<Row> fresh);

    QList<Row> rows_;
    QString error_;
    bool loading_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
