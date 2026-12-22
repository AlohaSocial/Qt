// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G70 — a direct-message conversation as a chat: its messages in order
// (the direct posts of the last message's thread), mine on one side, and a
// box to answer in. A new message picks its recipients first.

#include "aloha/network/ApiClient.h"

#include <QHash>
#include <QObject>
#include <QUuid>
#include <QVariantList>

namespace aloha::ui {

class ChatController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    /// "@a@x @b@y" — who the conversation is with.
    Q_PROPERTY(QString handles READ handles NOTIFY changed)
    /// [{id, mine, author, avatar, initials, hue, styled, plain, time, media}]
    Q_PROPERTY(QVariantList messages READ messages NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool sending READ sending NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /// What is being written in this conversation. Each keeps its own, and it
    /// stays until the server has taken the message.
    Q_PROPERTY(QString draft READ draft WRITE setDraft NOTIFY draftChanged)
    /// Another number for every conversation opened, to tell whether an
    /// answer still concerns the one shown.
    Q_PROPERTY(int conversation READ conversation NOTIFY changed)
    /// [{id, name, handle, avatar}] — recipients found for a new message.
    Q_PROPERTY(QVariantList recipientResults READ recipientResults NOTIFY recipientsChanged)

public:
    explicit ChatController(QObject* parent = nullptr);
    void setClient(network::ApiClient*, const QString& selfAccountId);

    [[nodiscard]] bool isOpen() const { return open_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString handles() const { return handles_; }
    [[nodiscard]] QVariantList messages() const { return messages_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool sending() const { return talks_.value(key()).sending; }
    [[nodiscard]] QString draft() const { return talks_.value(key()).draft; }
    void setDraft(const QString&);
    [[nodiscard]] int conversation() const { return conversation_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QVariantList recipientResults() const { return recipients_; }

    /// Opens the conversation whose last message is `lastStatusId`.
    Q_INVOKABLE void openConversation(const QString& title, const QString& handles,
                                      const QString& lastStatusId);
    /// A new conversation with these people (handles separated by spaces).
    Q_INVOKABLE void startNew(const QString& handles, const QString& title);
    Q_INVOKABLE void close();
    Q_INVOKABLE void reload();
    /// Sends `text` to the conversation: a direct post answering its last
    /// message, naming everyone in it.
    Q_INVOKABLE void send(const QString& text);
    /// Sends the draft.
    Q_INVOKABLE void sendDraft() { send(draft()); }
    Q_INVOKABLE void searchRecipients(const QString& query);

Q_SIGNALS:
    void changed();
    void recipientsChanged();
    void draftChanged();
    /// A message went out; the inbox should refresh.
    void sent();

private:
    void load(const QString& statusId);
    /// A conversation as the person left it.
    struct Talk {
        QString draft;
        bool sending = false;
        /// The words and key of the last attempt: the same words again are
        /// the same message.
        QString attempt;
        QString attemptKey;
    };
    /// Whose conversation this is, and with whom.
    [[nodiscard]] QString key() const { return self_ + u'|' + handles_; }
    QHash<QString, Talk> talks_;
    int conversation_ = 0;

    network::ApiClient* client_ = nullptr;
    QString self_;
    bool open_ = false;
    QString title_;
    QString handles_;
    QString lastStatusId_;
    QVariantList messages_;
    QVariantList recipients_;
    bool loading_ = false;
    QString error_;
    int generation_ = 0;
};

}  // namespace aloha::ui
