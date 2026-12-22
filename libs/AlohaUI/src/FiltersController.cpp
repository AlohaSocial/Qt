// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/FiltersController.h"

#include "aloha/ui/ReplyGuard.h"

#include "aloha/network/Endpoint.h"

#include <QJsonArray>

namespace aloha::ui {

FiltersController::FiltersController(QObject* parent) : QObject(parent) {}

void FiltersController::setClient(network::ApiClient* client)
{
    client_ = client;
    clear();
}

void FiltersController::clear()
{
    ++generation_;
    filters_.clear();
    loading_ = false;
    Q_EMIT changed();
}

QVariantList FiltersController::filters() const
{
    QVariantList out;
    for (const models::FilterV2& f : filters_) {
        QVariantList keywords;
        for (const models::FilterKeyword& k : f.keywords) {
            keywords.append(QVariantMap{{QStringLiteral("id"), k.id},
                                        {QStringLiteral("keyword"), k.keyword},
                                        {QStringLiteral("wholeWord"), k.wholeWord}});
        }
        out.append(QVariantMap{
            {QStringLiteral("id"), f.id},
            {QStringLiteral("title"), f.title},
            {QStringLiteral("action"), f.action == models::FilterAction::Hide ? QStringLiteral("hide")
                                                                              : QStringLiteral("warn")},
            {QStringLiteral("contexts"), f.contextsRaw},
            {QStringLiteral("keywords"), keywords},
            {QStringLiteral("postCount"), static_cast<int>(f.statusIds.size())},
            {QStringLiteral("expiresAt"), f.expiresAt ? QVariant(f.expiresAt->toLocalTime()) : QVariant()},
        });
    }
    return out;
}

void FiltersController::refresh()
{
    if (client_ == nullptr) {
        return;
    }
    loading_ = true;
    Q_EMIT changed();
    const int generation = generation_;
    client_->send(network::Endpoint::misc::filtersV2())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (r) {
                QList<models::FilterV2> list;
                for (const QJsonValue& v : r->array()) {
                    if (auto f = models::FilterV2::fromJson(v.toObject())) {
                        list.append(*f);
                    }
                }
                filters_ = list;
            }
            Q_EMIT changed();
        });
}

void FiltersController::save(const QVariantMap& filter)
{
    if (client_ == nullptr) {
        return;
    }
    const QString id = filter.value(QStringLiteral("id")).toString();
    QJsonObject payload;
    payload[u"title"] = filter.value(QStringLiteral("title")).toString().trimmed();
    payload[u"filter_action"] = filter.value(QStringLiteral("action")).toString() == QLatin1String("hide")
                                    ? QStringLiteral("hide") : QStringLiteral("warn");
    payload[u"context"] = QJsonArray::fromStringList(filter.value(QStringLiteral("contexts")).toStringList());
    const int expiresIn = filter.value(QStringLiteral("expiresIn")).toInt();
    payload[u"expires_in"] = expiresIn > 0 ? QJsonValue(expiresIn) : QJsonValue();

    // Keywords: the ones kept or new, and — on an update — the ones that went.
    QJsonArray keywords;
    QStringList keptIds;
    for (const QVariant& v : filter.value(QStringLiteral("keywords")).toList()) {
        const QVariantMap k = v.toMap();
        const QString word = k.value(QStringLiteral("keyword")).toString().trimmed();
        if (word.isEmpty()) {
            continue;
        }
        QJsonObject entry{{QStringLiteral("keyword"), word},
                          {QStringLiteral("whole_word"), k.value(QStringLiteral("wholeWord")).toBool()}};
        const QString keywordId = k.value(QStringLiteral("id")).toString();
        if (!keywordId.isEmpty()) {
            entry[u"id"] = keywordId;
            keptIds.append(keywordId);
        }
        keywords.append(entry);
    }
    if (!id.isEmpty()) {
        for (const models::FilterV2& f : std::as_const(filters_)) {
            if (f.id != id) {
                continue;
            }
            for (const models::FilterKeyword& k : f.keywords) {
                if (!keptIds.contains(k.id)) {
                    keywords.append(QJsonObject{{QStringLiteral("id"), k.id},
                                                {QStringLiteral("_destroy"), true}});
                }
            }
        }
    }
    payload[u"keywords_attributes"] = keywords;

    const auto endpoint = id.isEmpty() ? network::Endpoint::misc::createFilter(payload)
                                       : network::Endpoint::misc::updateFilter(id, payload);
    client_->send(endpoint).then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
        if (!r) {
            Q_EMIT message(tr("Couldn't save the filter: %1").arg(
                r.error().serverMessage.isEmpty() ? r.error().toString() : r.error().serverMessage));
        }
        refresh();
    }));
}

void FiltersController::remove(const QString& id)
{
    if (client_ == nullptr) {
        return;
    }
    client_->send(network::Endpoint::misc::removeFilter(id))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>&) { refresh(); }));
}

void FiltersController::filterPost(const QString& filterId, const QString& statusId,
                                   const QString& newTitle)
{
    if (client_ == nullptr || statusId.isEmpty()) {
        return;
    }
    const auto add = [this, statusId](const QString& id) {
        client_->send(network::Endpoint::misc::addFilterStatus(id, statusId))
            .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
                Q_EMIT message(r ? tr("The post is filtered") : tr("Couldn't filter the post"));
                refresh();
            }));
    };
    if (!filterId.isEmpty()) {
        add(filterId);
        return;
    }
    const QJsonObject payload{
        {QStringLiteral("title"), newTitle.trimmed().isEmpty() ? tr("Filtered posts") : newTitle.trimmed()},
        {QStringLiteral("filter_action"), QStringLiteral("hide")},
        {QStringLiteral("context"), QJsonArray{QStringLiteral("home"), QStringLiteral("public"),
                                               QStringLiteral("thread"), QStringLiteral("account"),
                                               QStringLiteral("notifications")}}};
    client_->send(network::Endpoint::misc::createFilter(payload))
        .then(this, whileCurrent(generation_, [this, add](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT message(tr("Couldn't create the filter"));
                return;
            }
            add(r->object().value(u"id").toString());
        }));
}

}  // namespace aloha::ui
