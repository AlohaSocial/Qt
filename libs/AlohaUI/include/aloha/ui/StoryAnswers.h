// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G19 — answering somebody's story (an emoji, or a sentence), and for one's
// own: who watched it and what they said. Told to the person who posted the
// story and to nobody else; it goes when the story goes. 06 §6.

#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class StoryAnswers : public QObject {
    Q_OBJECT
    /// The emoji offered, one press each.
    Q_PROPERTY(QStringList emoji READ emoji CONSTANT)
    Q_PROPERTY(int maxReply READ maxReply CONSTANT)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)

    /// The list that is open: [{accountId, name, handle, avatar, initials,
    /// hue, emoji, text, when}]; the last three only for answers.
    Q_PROPERTY(QVariantList people READ people NOTIFY listChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY listChanged)
    Q_PROPERTY(QString error READ error NOTIFY listChanged)

public:
    explicit StoryAnswers(QObject* parent = nullptr);
    /// Another account, or none: what is on its way back is not for it.
    void configure(network::ApiClient*);

    [[nodiscard]] static QStringList emoji();
    [[nodiscard]] static int maxReply();
    [[nodiscard]] bool sending() const { return sending_; }
    [[nodiscard]] QVariantList people() const { return people_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }

    Q_INVOKABLE void react(const QString& storyId, const QString& emoji);
    Q_INVOKABLE void reply(const QString& storyId, const QString& text);
    Q_INVOKABLE void loadViewers(const QString& storyId);
    Q_INVOKABLE void loadAnswers(const QString& storyId);

Q_SIGNALS:
    void sendingChanged();
    void listChanged();
    /// The reply arrived: the field may be emptied.
    void replied(const QString& storyId);
    /// A word to show over the story for a moment.
    void notice(const QString& text);

private:
    void send(const network::Endpoint&, const QString& storyId, bool isReply);
    void load(const network::Endpoint&, bool answers);
    void setSending(bool);

    network::ApiClient* client_ = nullptr;
    QVariantList people_;
    QString error_;
    bool sending_ = false;
    bool loading_ = false;
    /// Grows with every account and every list asked for.
    int account_ = 0;
    int list_ = 0;
};

}  // namespace aloha::ui
