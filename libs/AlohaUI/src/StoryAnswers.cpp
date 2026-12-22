// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/StoryAnswers.h"

#include "aloha/models/Account.h"
#include "aloha/network/Endpoint.h"
#include "aloha/ui/AvatarIdentity.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace aloha::ui {

using network::Endpoint;

StoryAnswers::StoryAnswers(QObject* parent) : QObject(parent) {}

void StoryAnswers::configure(network::ApiClient* client)
{
    ++account_;
    ++list_;
    client_ = client;
    people_.clear();
    error_.clear();
    loading_ = false;
    setSending(false);
    Q_EMIT listChanged();
}

QStringList StoryAnswers::emoji()
{
    // The Apple app's.
    return {QStringLiteral("😂"), QStringLiteral("😍"), QStringLiteral("🔥"), QStringLiteral("🎉"),
            QStringLiteral("👍"), QStringLiteral("❤️"), QStringLiteral("😮"), QStringLiteral("✨")};
}

int StoryAnswers::maxReply() { return Endpoint::stories::kMaxReply; }

void StoryAnswers::setSending(bool sending)
{
    if (sending_ != sending) {
        sending_ = sending;
        Q_EMIT sendingChanged();
    }
}

void StoryAnswers::react(const QString& storyId, const QString& emoji)
{
    if (!emoji.isEmpty()) {
        send(Endpoint::stories::react(storyId, emoji), storyId, false);
    }
}

void StoryAnswers::reply(const QString& storyId, const QString& text)
{
    if (const QString words = text.trimmed(); !words.isEmpty()) {
        send(Endpoint::stories::reply(storyId, words), storyId, true);
    }
}

void StoryAnswers::send(const Endpoint& endpoint, const QString& storyId, bool isReply)
{
    if (client_ == nullptr || storyId.isEmpty() || sending_) {
        return;
    }
    setSending(true);
    const int account = account_;
    client_->send(endpoint).then(this, [this, account, storyId, isReply](
                                           const network::Result<network::Response>& r) {
        if (account != account_) {
            return;
        }
        setSending(false);
        if (r) {
            Q_EMIT notice(isReply ? tr("Reply sent") : tr("Reaction sent"));
            if (isReply) {
                Q_EMIT replied(storyId);
            }
        } else if (r.error().httpStatus == 404) {
            Q_EMIT notice(tr("This story is no longer there."));
        } else if (r.error().serverMessage.contains(QLatin1String("already answered"))) {
            // Pixelfed's limit, and Nextcloud Social's: five to a story.
            Q_EMIT notice(tr("You have answered this story often enough."));
        } else {
            Q_EMIT notice(isReply ? tr("That reply didn't send.") : tr("That reaction didn't send."));
        }
    });
}

void StoryAnswers::loadViewers(const QString& storyId)
{
    load(Endpoint::stories::viewers(storyId), false);
}

void StoryAnswers::loadAnswers(const QString& storyId)
{
    load(Endpoint::stories::answers(storyId), true);
}

void StoryAnswers::load(const Endpoint& endpoint, bool answers)
{
    if (client_ == nullptr) {
        return;
    }
    const int list = ++list_;
    people_.clear();
    error_.clear();
    loading_ = true;
    Q_EMIT listChanged();
    client_->send(endpoint).then(this, [this, list, answers](
                                           const network::Result<network::Response>& r) {
        if (list != list_) {
            return;
        }
        loading_ = false;
        if (!r) {
            error_ = answers ? tr("Reactions to this story could not be loaded.")
                             : tr("Who watched this story could not be loaded.");
            Q_EMIT listChanged();
            return;
        }
        const QJsonArray rows = answers
            ? r->object().value(u"reactions").toArray()
            : QJsonDocument::fromJson(r->body).array();
        for (const QJsonValue& v : rows) {
            const QJsonObject row = v.toObject();
            const auto account = models::Account::fromJson(
                answers ? row.value(u"account").toObject() : row);
            if (!account) {
                continue;   // an account the server cannot name any more
            }
            const QString said = row.value(u"content").toString();
            const bool isReply = row.value(u"type").toString() == QLatin1String("reply");
            people_.append(QVariantMap{
                {QStringLiteral("accountId"), account->id},
                {QStringLiteral("name"), account->bestName()},
                {QStringLiteral("handle"), QLatin1Char('@') + account->acct},
                {QStringLiteral("avatar"),
                 account->avatarStatic ? account->avatarStatic->toString() : QString()},
                {QStringLiteral("initials"), avatarInitials(*account)},
                {QStringLiteral("hue"), avatarHue(*account)},
                {QStringLiteral("emoji"), answers && !isReply ? said : QString()},
                {QStringLiteral("text"), answers && isReply ? said : QString()},
                {QStringLiteral("when"),
                 QDateTime::fromString(row.value(u"created_at").toString(), Qt::ISODate)}});
        }
        Q_EMIT listChanged();
    });
}

}  // namespace aloha::ui
