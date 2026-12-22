// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/NotificationPolicyController.h"

#include "aloha/ui/ReplyGuard.h"

#include "aloha/html/Parser.h"
#include "aloha/network/Endpoint.h"

#include <QJsonArray>
#include <QJsonObject>

namespace aloha::ui {

NotificationPolicyController::NotificationPolicyController(QObject* parent) : QObject(parent) {}

void NotificationPolicyController::setClient(network::ApiClient* client)
{
    client_ = client;
    clear();
}

void NotificationPolicyController::clear()
{
    ++generation_;
    policy_.clear();
    requests_.clear();
    pending_ = 0;
    available_ = false;
    loading_ = false;
    Q_EMIT changed();
}

void NotificationPolicyController::refresh()
{
    if (client_ == nullptr) {
        return;
    }
    const int generation = generation_;
    client_->send(network::Endpoint::notifications::policy())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            // A server without the route (404) has no policy to show.
            available_ = static_cast<bool>(r);
            if (r) {
                const QJsonObject o = r->object();
                policy_.clear();
                for (const char* key : {"for_not_following", "for_not_followers", "for_new_accounts",
                                        "for_private_mentions", "for_limited_accounts"}) {
                    const QJsonValue v = o.value(QString::fromLatin1(key));
                    // v1 policies answer booleans: true = filter.
                    policy_.insert(QString::fromLatin1(key),
                                   v.isBool() ? (v.toBool() ? QStringLiteral("filter")
                                                            : QStringLiteral("accept"))
                                              : v.toString(QStringLiteral("accept")));
                }
                pending_ = o.value(u"summary").toObject().value(u"pending_requests_count").toInt();
            }
            Q_EMIT changed();
        });
}

void NotificationPolicyController::setPolicyValue(const QString& key, const QString& value)
{
    if (client_ == nullptr || policy_.value(key).toString() == value) {
        return;
    }
    policy_.insert(key, value);
    Q_EMIT changed();
    client_->send(network::Endpoint::notifications::setPolicy(QJsonObject{{key, value}}))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>&) { refresh(); }));
}

void NotificationPolicyController::loadRequests()
{
    if (client_ == nullptr) {
        return;
    }
    loading_ = true;
    Q_EMIT changed();
    const int generation = generation_;
    client_->send(network::Endpoint::notifications::requests())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            requests_.clear();
            if (r) {
                for (const QJsonValue& v : r->array()) {
                    const QJsonObject o = v.toObject();
                    const QJsonObject a = o.value(u"account").toObject();
                    const QJsonObject last = o.value(u"last_status").toObject();
                    requests_.append(QVariantMap{
                        {QStringLiteral("id"), o.value(u"id").toString()},
                        {QStringLiteral("accountId"), a.value(u"id").toString()},
                        {QStringLiteral("name"), a.value(u"display_name").toString().isEmpty()
                                                     ? a.value(u"username").toString()
                                                     : a.value(u"display_name").toString()},
                        {QStringLiteral("handle"), u'@' + a.value(u"acct").toString()},
                        {QStringLiteral("avatar"), a.value(u"avatar_static").toString()},
                        {QStringLiteral("count"), o.value(u"notifications_count").toString().toInt()},
                        {QStringLiteral("excerpt"),
                         html::Parser::plainText(last.value(u"content").toString()).left(160)}});
                }
            }
            Q_EMIT changed();
        });
}

void NotificationPolicyController::accept(const QString& id) { decide(id, true); }
void NotificationPolicyController::dismiss(const QString& id) { decide(id, false); }

void NotificationPolicyController::decide(const QString& id, bool accept)
{
    if (client_ == nullptr) {
        return;
    }
    // Gone from the list at once; the answer only confirms it.
    for (qsizetype i = 0; i < requests_.size(); ++i) {
        if (requests_.at(i).toMap().value(QStringLiteral("id")).toString() == id) {
            requests_.removeAt(i);
            pending_ = std::max(0, pending_ - 1);
            break;
        }
    }
    Q_EMIT changed();
    const auto endpoint = accept ? network::Endpoint::notifications::acceptRequest(id)
                                 : network::Endpoint::notifications::dismissRequest(id);
    client_->send(endpoint).then(this, whileCurrent(generation_, [this, accept](const network::Result<network::Response>& r) {
        if (r && accept) {
            Q_EMIT accepted();
        }
        refresh();
    }));
}

}  // namespace aloha::ui
