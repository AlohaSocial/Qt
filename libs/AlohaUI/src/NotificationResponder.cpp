// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/NotificationResponder.h"

#include "aloha/network/ApiClient.h"
#include "aloha/network/Endpoint.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/DraftRepository.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/SettingsController.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QUuid>

Q_LOGGING_CATEGORY(lcResponder, "aloha.ui.notifications")

namespace aloha::ui {

using network::Endpoint;

QString NotificationSubject::toPayload() const
{
    const QJsonObject o{{QStringLiteral("account"), accountId},
                        {QStringLiteral("status"), statusId},
                        {QStringLiteral("author"), author},
                        {QStringLiteral("visibility"), visibility},
                        {QStringLiteral("newest"), newestId},
                        {QStringLiteral("target"), target}};
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

NotificationSubject NotificationSubject::fromPayload(const QString& payload)
{
    const QJsonObject o = QJsonDocument::fromJson(payload.toUtf8()).object();
    return {o.value(u"account").toString(), o.value(u"status").toString(),
            o.value(u"author").toString(),  o.value(u"visibility").toString(),
            o.value(u"newest").toString(),  o.value(u"target").toString()};
}

NotificationResponder::NotificationResponder(store::AccountRepository* accounts,
                                             store::DraftRepository* drafts,
                                             QNetworkAccessManager* network, QObject* parent)
    : QObject(parent), accounts_(accounts), drafts_(drafts), network_(network)
{
}

QList<platform::NotificationAction> NotificationResponder::actionsFor(bool mention,
                                                                      const models::Status* status)
{
    const platform::NotificationAction read{QString::fromLatin1(kRead), tr("Mark as read"),
                                            false, {}, {}};
    if (!mention || status == nullptr) {
        return {read};
    }
    QList<platform::NotificationAction> out{
        {QString::fromLatin1(kReply), tr("Reply"), true, tr("Write a reply"), tr("Send")},
        {QString::fromLatin1(kLike), tr("Favorite"), false, {}, {}}};
    if (status->visibilityRaw != QLatin1String("private")
        && status->visibilityRaw != QLatin1String("direct")) {
        out.append({QString::fromLatin1(kBoost), tr("Boost"), false, {}, {}});
    }
    out.append(read);
    return out;
}

QList<QList<platform::NotificationAction>> NotificationResponder::actionSets()
{
    models::Status open;
    open.visibilityRaw = QStringLiteral("public");
    models::Status direct;
    direct.visibilityRaw = QStringLiteral("direct");
    return {actionsFor(true, &open), actionsFor(true, &direct), actionsFor(false, nullptr)};
}

QJsonObject NotificationResponder::replyPayload(const QString& typed, const models::Status& status,
                                                const QString& viewerServerId,
                                                const QString& defaultVisibility)
{
    const QString words = typed.trimmed();
    QStringList handles;
    const auto addressee = [&](const QString& id, const QString& acct) {
        const QString handle = u'@' + acct;
        if (acct.isEmpty() || (!viewerServerId.isEmpty() && id == viewerServerId)
            || handles.contains(handle, Qt::CaseInsensitive)
            || words.contains(handle, Qt::CaseInsensitive)) {
            return;
        }
        handles.append(handle);
    };
    addressee(status.account.id, status.account.acct);
    for (const models::Mention& m : status.mentions) {
        addressee(m.id, m.acct);
    }
    handles.append(words);

    QString visibility = defaultVisibility.isEmpty() ? QStringLiteral("public")
                                                     : defaultVisibility;
    if (ComposerController::visibilityRank(status.visibilityRaw)
        > ComposerController::visibilityRank(visibility)) {
        visibility = status.visibilityRaw;
    }
    QJsonObject payload{{QStringLiteral("status"), handles.join(u' ')},
                        {QStringLiteral("in_reply_to_id"), status.id},
                        {QStringLiteral("visibility"), visibility}};
    if (status.hasContentWarning()) {
        payload[u"spoiler_text"] = status.spoilerText;
    }
    if (status.sensitive) {
        payload[u"sensitive"] = true;
    }
    return payload;
}

void NotificationResponder::respond(const QString& actionId, const NotificationSubject& subject,
                                    const QString& text)
{
    const bool replying = actionId == QLatin1String(kReply);
    if (replying && text.trimmed().isEmpty()) {
        Q_EMIT openRequested(subject.target);
        return;
    }
    const auto stored = accounts_ != nullptr ? accounts_->byId(subject.accountId) : std::nullopt;
    if (!stored) {
        // Signed out since. Nothing can be sent, but the words come back.
        if (replying) {
            Q_EMIT failed(subject, tr("Your reply wasn't sent"), text);
        }
        return;
    }
    const auto token = platform::CredentialStore::instance().retrieve(
        QString::fromLatin1(platform::CredentialStore::kTokenService), stored->id);
    if (!token || token->isEmpty() || stored->needsReauthentication) {
        if (replying) {
            giveBack(subject, {{QStringLiteral("status"), text}}, {});
        } else {
            Q_EMIT failed(subject, tr("That didn't work"),
                          tr("Sign in again as @%1 first.").arg(stored->handle));
        }
        return;
    }
    // Lives until its last answer is in.
    auto* client = new network::ApiClient(this);
    if (network_ != nullptr) {
        client->setNetworkAccessManager(network_);
    }
    client->setApiBase(stored->apiBase);
    client->setAccessToken(*token);
    if (replying) {
        reply(client, subject, text, stored->serverAccountId);
    } else {
        act(client, actionId, subject);
    }
}

void NotificationResponder::act(network::ApiClient* client, const QString& actionId,
                                const NotificationSubject& subject)
{
    if (actionId == QLatin1String(kRead) && !subject.newestId.isEmpty()) {
        client->send(Endpoint::misc::setMarkers({}, subject.newestId))
            .then(this, [this, client, subject](const network::Result<network::Response>& r) {
                client->deleteLater();
                // A server without markers has none to move; this computer
                // still knows it was read.
                if (r || r.error().httpStatus == 404) {
                    Q_EMIT markedRead(subject.accountId, subject.newestId);
                } else {
                    Q_EMIT failed(subject, tr("Couldn't mark this as read"), r.error().toString());
                }
            });
        return;
    }
    const bool like = actionId == QLatin1String(kLike);
    if ((!like && actionId != QLatin1String(kBoost)) || subject.statusId.isEmpty()) {
        client->deleteLater();
        return;
    }
    client->send(like ? Endpoint::statuses::favourite(subject.statusId, true)
                      : Endpoint::statuses::reblog(subject.statusId, true))
        .then(this, [this, client, subject, like](const network::Result<network::Response>& r) {
            client->deleteLater();
            if (!r) {
                Q_EMIT failed(subject,
                              like ? tr("The post wasn't favorited") : tr("The post wasn't boosted"),
                              r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
                return;
            }
            if (const auto fresh = models::Status::fromJson(r->object())) {
                // A boost answers with the boost; the post is inside it.
                Q_EMIT statusChanged(subject.accountId, fresh->displayed());
            }
        });
}

void NotificationResponder::reply(network::ApiClient* client, const NotificationSubject& subject,
                                  const QString& typed, const QString& viewerServerId)
{
    // The post as the server has it now: who it names, how private it is and
    // what it warns about may have changed since the notification.
    client->send(Endpoint::statuses::fetch(subject.statusId))
        .then(this, [this, client, subject, typed,
                     viewerServerId](const network::Result<network::Response>& r) {
            std::optional<models::Status> status;
            if (r) {
                if (auto read = models::Status::fromJson(r->object())) {
                    status = std::move(*read);
                }
            }
            if (!status) {
                qCInfo(lcResponder) << "the post to answer could not be read";
                giveBack(subject, {{QStringLiteral("status"), typed}}, {});
                client->deleteLater();
                return;
            }
            const QJsonObject payload =
                replyPayload(typed, status->displayed(), viewerServerId,
                             SettingsController::storedDefaultVisibility(subject.accountId));
            const QString key = QUuid::createUuid().toString(QUuid::WithoutBraces);
            client->send(Endpoint::statuses::create(payload, key))
                .then(this, [this, client, subject, payload,
                             key](const network::Result<network::Response>& sent) {
                    client->deleteLater();
                    if (sent) {
                        Q_EMIT replied(subject.accountId, subject.statusId);
                    } else {
                        qCInfo(lcResponder) << "reply failed:" << sent.error().toString();
                        giveBack(subject, payload, key);
                    }
                });
        });
}

void NotificationResponder::giveBack(const NotificationSubject& subject,
                                     const QJsonObject& payload, const QString& key)
{
    const QString text = payload.value(u"status").toString();
    if (drafts_ != nullptr) {
        store::Draft d;
        d.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        d.accountId = subject.accountId;
        d.body = text;
        d.spoilerText = payload.value(u"spoiler_text").toString();
        d.visibility = payload.value(u"visibility").toString(subject.visibility);
        d.inReplyToId = subject.statusId;
        // The same key when it is sent from Drafts: a reply that did arrive
        // although its answer was lost is not posted twice.
        d.idempotencyKey = key;
        d.extra = {{QStringLiteral("sensitive"), payload.value(u"sensitive").toBool()},
                   {QStringLiteral("replyToHandle"), subject.author}};
        if (drafts_->save(d)) {
            Q_EMIT failed(subject, tr("Your reply wasn't sent"),
                          tr("It is kept in your drafts: %1").arg(text));
            return;
        }
    }
    Q_EMIT failed(subject, tr("Your reply wasn't sent"), text);
}

}  // namespace aloha::ui
