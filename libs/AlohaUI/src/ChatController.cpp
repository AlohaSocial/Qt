// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ChatController.h"

#include "aloha/html/Parser.h"
#include "aloha/models/Json.h"
#include "aloha/models/Status.h"
#include "aloha/network/Endpoint.h"
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QQmlEngine>
#include <QRegularExpression>

#include <algorithm>

namespace aloha::ui {

ChatController::ChatController(QObject* parent) : QObject(parent)
{
    connect(this, &ChatController::changed, this, &ChatController::canSendChanged);
    connect(this, &ChatController::draftChanged, this, &ChatController::canSendChanged);
}

void ChatController::setClient(network::ApiClient* client, const QString& accountId,
                               const QString& selfAccountId)
{
    close();
    client_ = client;
    account_ = accountId;
    self_ = selfAccountId;
    ++recipientRequest_;
    recipients_.clear();
    Q_EMIT recipientsChanged();
    Q_EMIT draftChanged();
}

void ChatController::setUploader(network::MediaUploader* uploader, int maxAttachments)
{
    uploader_ = uploader;
    maxAttachments_ = maxAttachments;
}

void ChatController::forgetAccount(const QString& accountId)
{
    for (auto it = talks_.begin(); it != talks_.end();) {
        if (it.key().startsWith(accountId + u'|')) {
            delete it->tray;
            it = talks_.erase(it);
        } else {
            ++it;
        }
    }
    Q_EMIT draftChanged();
}

AttachmentModel* ChatController::attachments()
{
    // One for each conversation, so that a file goes on uploading while
    // another one is looked at, and lands in this one.
    AttachmentModel*& tray = talks_[key()].tray;
    if (tray == nullptr) {
        tray = new AttachmentModel(uploader_, this);
        QQmlEngine::setObjectOwnership(tray, QQmlEngine::CppOwnership);
        connect(tray, &AttachmentModel::countChanged, this, &ChatController::canSendChanged);
        connect(tray, &AttachmentModel::dataChanged, this, &ChatController::canSendChanged);
        connect(tray, &AttachmentModel::rejected, this,
                [this, tray = tray](const QString& reason) {
                    if (talks_.value(key()).tray == tray) {
                        error_ = reason;
                        Q_EMIT changed();
                    }
                });
    }
    tray->setMaxAttachments(maxAttachments_);
    return tray;
}

bool ChatController::canSend() const
{
    const Talk talk = talks_.value(key());
    const bool files = talk.tray != nullptr && talk.tray->rowCount() > 0;
    return open_ && client_ != nullptr && !talk.sending
        && (files || !talk.draft.trimmed().isEmpty()) && !(files && talk.tray->busy());
}

void ChatController::openConversation(const QString& title, const QString& handles,
                                      const QString& lastStatusId)
{
    ++generation_;
    ++conversation_;
    loading_ = false;
    lastStatusId_.clear();
    open_ = true;
    title_ = title;
    handles_ = handles.simplified();
    error_.clear();
    setMessages({});
    Q_EMIT changed();
    Q_EMIT draftChanged();
    load(lastStatusId);
}

void ChatController::startNew(const QString& handles, const QString& title)
{
    ++generation_;
    ++conversation_;
    loading_ = false;
    open_ = true;
    title_ = title.isEmpty() ? handles : title;
    handles_ = handles.simplified();
    lastStatusId_.clear();
    setMessages({});
    error_.clear();
    Q_EMIT changed();
    Q_EMIT draftChanged();
}

void ChatController::setDraft(const QString& text)
{
    if (open_ && talks_.value(key()).draft != text) {
        talks_[key()].draft = text;
        Q_EMIT draftChanged();
    }
}

void ChatController::close()
{
    ++generation_;
    ++conversation_;
    open_ = false;
    setMessages({});
    lastStatusId_.clear();
    error_.clear();
    loading_ = false;
    Q_EMIT changed();
}

void ChatController::setMessages(QVariantList messages)
{
    if (messages_ == messages) {
        return;
    }
    messages_ = std::move(messages);
    Q_EMIT messagesChanged();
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
                // A long thread is not a GUI-thread workload. The worker only
                // owns value data; the following continuation alone updates the
                // controller, on its own thread and for the current conversation.
                .then(QtFuture::Launch::Async, [last, self = self_](const network::Result<network::Response>& context) {
                    const QJsonObject thread = context ? context->object() : QJsonObject();
                    QJsonArray all;
                    if (context) {
                        for (const QJsonValue& v : thread.value(u"ancestors").toArray()) {
                            all.append(v);
                        }
                    }
                    all.append(last);
                    if (context) {
                        for (const QJsonValue& v : thread.value(u"descendants").toArray()) {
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
                    list.reserve(statuses.size());
                    const QDateTime now = QDateTime::currentDateTimeUtc();
                    for (const models::Status& s : std::as_const(statuses)) {
                        const html::RichText rich = html::Parser::parseStatus(s);
                        list.append(QVariantMap{
                            {QStringLiteral("id"), s.id},
                            {QStringLiteral("mine"), s.account.id == self},
                            {QStringLiteral("author"), s.account.bestName()},
                            {QStringLiteral("avatar"), s.account.avatarStatic ? s.account.avatarStatic->toString() : QString()},
                            {QStringLiteral("initials"), avatarInitials(s.account)},
                            {QStringLiteral("hue"), avatarHue(s.account)},
                            {QStringLiteral("styled"), rich.styledWithAddresses()},
                            {QStringLiteral("plain"), rich.plain},
                            {QStringLiteral("time"), s.createdAt ? relativeTime(*s.createdAt, now) : QString()},
                            {QStringLiteral("attachments"), attachmentMaps(s.attachments)},
                            {QStringLiteral("sensitive"), s.sensitive}});
                    }
                    return list;
                }).then(this, [this, generation](QVariantList list) {
                    if (generation != generation_) {
                        return;
                    }
                    loading_ = false;
                    if (!list.isEmpty()) {
                        lastStatusId_ = list.last().toMap().value(QStringLiteral("id")).toString();
                    }
                    setMessages(std::move(list));
                    Q_EMIT changed();
                });
        });
}

ChatController::Outgoing ChatController::outgoing(const QString& text) const
{
    return {key(), handles_, lastStatusId_, text, conversation_, nullptr};
}

void ChatController::send(const QString& text)
{
    if (open_ && client_ != nullptr && !text.trimmed().isEmpty() && !sending()) {
        deliver(outgoing(text));
    }
}

void ChatController::sendDraft()
{
    if (!canSend()) {
        return;
    }
    Outgoing message = outgoing(draft());
    message.tray = attachments();
    if (const QString problem = message.tray->problem(); !problem.isEmpty()) {
        error_ = problem;
        Q_EMIT changed();
        return;
    }
    if (!message.tray->saveDescriptions()) {
        deliver(message);
        return;
    }
    // The descriptions first: once the message is out, the server takes no
    // more of them.
    talks_[message.talk].sending = true;
    error_.clear();
    Q_EMIT changed();
    connect(message.tray, &AttachmentModel::descriptionsSettled, this,
            [this, message, client = QPointer(client_)](bool ok) {
                talks_[message.talk].sending = false;
                if (ok && client != nullptr && client == client_) {
                    deliver(message);
                    return;
                }
                if (!ok && message.conversation == conversation_) {
                    error_ = message.tray->problem();
                }
                Q_EMIT changed();
            }, Qt::SingleShotConnection);
}

void ChatController::deliver(const Outgoing& message)
{
    const QString body = message.text.trimmed();
    // Everyone in the conversation is named, or the message reaches no one.
    QStringList missing;
    for (const QString& handle : message.handles.split(u' ', Qt::SkipEmptyParts)) {
        // The whole name: "@bobby" does not name "@bob".
        const QRegularExpression named(
            QStringLiteral(R"((^|[^\w@])%1(?![\w@-]|\.\w))").arg(QRegularExpression::escape(handle)),
            QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
        if (!named.match(body).hasMatch()) {
            missing.append(handle);
        }
    }
    const QString status = (missing.join(u' ') + u' ' + body).trimmed();
    const QStringList media = message.tray != nullptr ? message.tray->readyMediaIds() : QStringList();
    Talk& talk = talks_[message.talk];
    // The same words with the same files again are the same message.
    if (const QString attempt = status + u'\n' + media.join(u','); attempt != talk.attempt) {
        talk.attempt = attempt;
        talk.attemptKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    QJsonObject payload{{QStringLiteral("status"), status},
                        {QStringLiteral("visibility"), QStringLiteral("direct")}};
    if (!message.inReplyTo.isEmpty()) {
        payload[u"in_reply_to_id"] = message.inReplyTo;
    }
    if (!media.isEmpty()) {
        payload[u"media_ids"] = QJsonArray::fromStringList(media);
    }
    talk.sending = true;
    error_.clear();
    Q_EMIT changed();
    client_->send(network::Endpoint::statuses::create(payload, talk.attemptKey))
        .then(this, [this, message](const network::Result<network::Response>& r) {
            if (!talks_.contains(message.talk)) {
                return;   // the account was removed
            }
            Talk& from = talks_[message.talk];
            from.sending = false;
            const bool shown = message.conversation == conversation_;
            const bool held = !r && r.error().heldForReview;
            if (!r && !held) {
                // What was written stays in the box, to be sent again.
                if (shown) {
                    error_ = tr("Your message wasn't sent. %1")
                                 .arg(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                        : r.error().serverMessage);
                }
                Q_EMIT changed();
                return;
            }
            from.attempt.clear();
            if (message.tray != nullptr) {
                message.tray->clear();
            }
            if (talks_[message.talk].draft == message.text) {
                talks_[message.talk].draft.clear();
                Q_EMIT draftChanged();
            }
            if (held) {
                if (shown) {
                    error_ = r.error().serverMessage;
                }
                Q_EMIT changed();
                return;
            }
            Q_EMIT changed();
            Q_EMIT sent();
            if (shown) {
                load(models::readId(r->object().value(u"id")));
            }
        });
}

void ChatController::searchRecipients(const QString& query)
{
    if (client_ == nullptr || query.trimmed().size() < 1) {
        ++recipientRequest_;
        recipients_.clear();
        Q_EMIT recipientsChanged();
        return;
    }
    client_->send(network::Endpoint::accounts::search(query.trimmed(), 8))
        .then(this, [this, request = ++recipientRequest_](const network::Result<network::Response>& r) {
            if (request != recipientRequest_) {
                return;
            }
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
