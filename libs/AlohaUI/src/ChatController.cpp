// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ChatController.h"

#include "aloha/html/Parser.h"
#include "aloha/models/Status.h"
#include "aloha/network/Endpoint.h"
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

namespace aloha::ui {

ChatController::ChatController(QObject* parent) : QObject(parent) {}

void ChatController::setClient(network::ApiClient* client, const QString& selfAccountId)
{
    client_ = client;
    self_ = selfAccountId;
    close();
}

void ChatController::openConversation(const QString& title, const QString& handles,
                                      const QString& lastStatusId)
{
    open_ = true;
    title_ = title;
    handles_ = handles;
    error_.clear();
    messages_.clear();
    Q_EMIT changed();
    load(lastStatusId);
}

void ChatController::startNew(const QString& handles, const QString& title)
{
    open_ = true;
    title_ = title.isEmpty() ? handles : title;
    handles_ = handles.simplified();
    lastStatusId_.clear();
    messages_.clear();
    error_.clear();
    Q_EMIT changed();
}

void ChatController::close()
{
    ++generation_;
    open_ = false;
    messages_.clear();
    lastStatusId_.clear();
    error_.clear();
    loading_ = false;
    Q_EMIT changed();
}

void ChatController::reload()
{
    if (!lastStatusId_.isEmpty()) {
        load(lastStatusId_);
    }
}

void ChatController::load(const QString& statusId)
{
    if (client_ == nullptr || statusId.isEmpty()) {
        return;
    }
    lastStatusId_ = statusId;
    loading_ = true;
    Q_EMIT changed();
    const int generation = ++generation_;
    client_->send(network::Endpoint::statuses::fetch(statusId))
        .then(this, [this, statusId, generation](const network::Result<network::Response>& focused) {
            if (generation != generation_) {
                return;
            }
            if (!focused) {
                loading_ = false;
                error_ = tr("Couldn't load the conversation.");
                Q_EMIT changed();
                return;
            }
            const QJsonObject last = focused->object();
            client_->send(network::Endpoint::statuses::context(statusId))
                .then(this, [this, last, generation](const network::Result<network::Response>& context) {
                    if (generation != generation_) {
                        return;
                    }
                    loading_ = false;
                    QJsonArray all;
                    if (context) {
                        for (const QJsonValue& v : context->object().value(u"ancestors").toArray()) {
                            all.append(v);
                        }
                    }
                    all.append(last);
                    if (context) {
                        for (const QJsonValue& v : context->object().value(u"descendants").toArray()) {
                            all.append(v);
                        }
                    }
                    QList<models::Status> statuses;
                    for (const QJsonValue& v : all) {
                        if (auto s = models::Status::fromJson(v.toObject())) {
                            // A conversation is its direct messages; a public
                            // post it grew out of is not part of the chat.
                            if (s->visibility == models::Visibility::Direct) {
                                statuses.append(*s);
                            }
                        }
                    }
                    std::stable_sort(statuses.begin(), statuses.end(),
                                     [](const models::Status& a, const models::Status& b) {
                                         return a.createdAt.value_or(QDateTime())
                                              < b.createdAt.value_or(QDateTime());
                                     });
                    QVariantList list;
                    const QDateTime now = QDateTime::currentDateTimeUtc();
                    for (const models::Status& s : std::as_const(statuses)) {
                        const html::RichText rich = html::Parser::parseStatus(s);
                        list.append(QVariantMap{
                            {QStringLiteral("id"), s.id},
                            {QStringLiteral("mine"), s.account.id == self_},
                            {QStringLiteral("author"), s.account.bestName()},
                            {QStringLiteral("avatar"), s.account.avatarStatic ? s.account.avatarStatic->toString() : QString()},
                            {QStringLiteral("initials"), avatarInitials(s.account)},
                            {QStringLiteral("hue"), avatarHue(s.account)},
                            {QStringLiteral("styled"), rich.styled},
                            {QStringLiteral("plain"), rich.plain},
                            {QStringLiteral("time"), s.createdAt ? relativeTime(*s.createdAt, now) : QString()},
                            {QStringLiteral("media"), static_cast<int>(s.attachments.size())}});
                        lastStatusId_ = s.id;
                    }
                    messages_ = list;
                    Q_EMIT changed();
                });
        });
}

void ChatController::send(const QString& text)
{
    const QString body = text.trimmed();
    if (client_ == nullptr || body.isEmpty() || sending_) {
        return;
    }
    // Everyone in the conversation is named, or the message reaches no one.
    QString status = body;
    for (const QString& handle : handles_.split(u' ', Qt::SkipEmptyParts)) {
        if (!status.contains(handle, Qt::CaseInsensitive)) {
            status = handle + u' ' + status;
        }
    }
    if (status != pendingText_) {
        pendingText_ = status;
        pendingKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    QJsonObject payload{{QStringLiteral("status"), status},
                        {QStringLiteral("visibility"), QStringLiteral("direct")}};
    if (!lastStatusId_.isEmpty()) {
        payload[u"in_reply_to_id"] = lastStatusId_;
    }
    sending_ = true;
    error_.clear();
    Q_EMIT changed();
    client_->send(network::Endpoint::statuses::create(payload, pendingKey_))
        .then(this, [this](const network::Result<network::Response>& r) {
            sending_ = false;
            if (!r) {
                error_ = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                           : r.error().serverMessage;
                Q_EMIT changed();
                return;
            }
            pendingText_.clear();
            const QString id = r->object().value(u"id").toString();
            Q_EMIT sent();
            load(id);
        });
}

void ChatController::searchRecipients(const QString& query)
{
    if (client_ == nullptr || query.trimmed().size() < 1) {
        recipients_.clear();
        Q_EMIT recipientsChanged();
        return;
    }
    client_->send(network::Endpoint::accounts::search(query.trimmed(), 8))
        .then(this, [this](const network::Result<network::Response>& r) {
            recipients_.clear();
            if (r) {
                for (const QJsonValue& v : r->array()) {
                    const QJsonObject a = v.toObject();
                    recipients_.append(QVariantMap{
                        {QStringLiteral("id"), a.value(u"id").toString()},
                        {QStringLiteral("name"), a.value(u"display_name").toString().isEmpty()
                                                     ? a.value(u"username").toString()
                                                     : a.value(u"display_name").toString()},
                        {QStringLiteral("handle"), u'@' + a.value(u"acct").toString()},
                        {QStringLiteral("avatar"), a.value(u"avatar_static").toString()}});
                }
            }
            Q_EMIT recipientsChanged();
        });
}

}  // namespace aloha::ui
