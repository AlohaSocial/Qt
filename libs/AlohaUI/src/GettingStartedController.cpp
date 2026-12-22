// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/GettingStartedController.h"

#include "aloha/models/Json.h"
#include "aloha/models/Status.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QVariantMap>

namespace aloha::ui {

using network::Endpoint;

namespace {
constexpr int kTags = 24;
constexpr int kPeople = 12;

/// Beside the account's other choices, so it goes with the account.
QString settledKey(const QString& accountId)
{
    return QStringLiteral("accounts/%1/gettingStarted").arg(accountId);
}
}  // namespace

GettingStartedController::GettingStartedController(QObject* parent)
    : QObject(parent), people_(this)
{
    connect(&people_, &AccountListModel::actionFailed, this, &GettingStartedController::actionFailed);
}

void GettingStartedController::setAccount(network::ApiClient* client, const QString& accountId,
                                          bool isNextcloudSocial)
{
    ++generation_;
    pending_ = 0;
    followed_ = false;
    client_ = accountId.isEmpty() ? nullptr : client;
    accountId_ = accountId;
    nextcloudSocial_ = isNextcloudSocial;
    tags_.clear();
    packs_.clear();
    people_.setClient(client_);
    people_.clear();
    Q_EMIT changed();
    Q_EMIT accountChanged();
}

bool GettingStartedController::settled() const
{
    return accountId_.isEmpty() || QSettings().value(settledKey(accountId_), false).toBool();
}

void GettingStartedController::consider(const models::Account& me)
{
    if (!settled() && me.followingCount <= kFewFollows) {
        Q_EMIT offered();
    }
}

void GettingStartedController::settle(const QString& accountId)
{
    if (accountId.isEmpty()) {
        return;
    }
    QSettings().setValue(settledKey(accountId), true);
    if (accountId != accountId_) {
        return;
    }
    for (int row = 0; row < people_.rowCount(); ++row) {
        const QModelIndex person = people_.index(row);
        followed_ = followed_ || person.data(AccountListModel::FollowingRole).toBool()
                 || person.data(AccountListModel::RequestedRole).toBool();
    }
    if (std::exchange(followed_, false)) {
        Q_EMIT followsChanged();
    }
}

QStringList GettingStartedController::steps() const
{
    QStringList steps;
    if (!tags_.isEmpty()) {
        steps.append(QStringLiteral("interests"));
    }
    if (people_.rowCount() > 0 || !packs_.isEmpty()) {
        steps.append(QStringLiteral("people"));
    }
    if (nextcloudSocial_) {
        steps.append(QStringLiteral("bringFollows"));
    }
    return steps;
}

void GettingStartedController::finishedOne()
{
    --pending_;
    Q_EMIT changed();
}

void GettingStartedController::load()
{
    if (client_ == nullptr) {
        return;
    }
    const int generation = ++generation_;
    tags_.clear();
    packs_.clear();
    people_.clear();
    pending_ = nextcloudSocial_ ? 3 : 2;
    Q_EMIT changed();

    // The tags already followed first: one of them must not look new.
    client_->send(Endpoint::discovery::followedTags())
        .then(this, [this, generation](const network::Result<network::Response>& followed) {
            if (generation != generation_) {
                return;
            }
            QSet<QString> mine;
            if (followed) {
                for (const models::Tag& t : models::lossyArray<models::Tag>(followed->array())) {
                    mine.insert(t.name.toLower());
                }
            }
            client_->send(Endpoint::discovery::trendingTags())
                .then(this, [this, generation, mine](const network::Result<network::Response>& r) {
                    if (generation != generation_) {
                        return;
                    }
                    if (r) {
                        for (const models::Tag& t : models::lossyArray<models::Tag>(r->array()).mid(0, kTags)) {
                            tags_.append(QVariantMap{
                                {QStringLiteral("name"), t.name},
                                {QStringLiteral("followed"), t.following || mine.contains(t.name.toLower())}});
                        }
                    }
                    finishedOne();
                });
        });

    client_->send(Endpoint::discovery::suggestions(kPeople))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            if (r) {
                // {source, account}, or bare accounts from an older server.
                QJsonArray accounts;
                for (const QJsonValue& v : r->array()) {
                    const QJsonObject o = v.toObject();
                    accounts.append(o.contains(u"account") ? o.value(u"account") : v);
                }
                people_.setAccounts(models::lossyArray<models::Account>(accounts));
            }
            finishedOne();
        });

    if (!nextcloudSocial_) {
        return;
    }
    Endpoint packs;
    packs.path = QStringLiteral("api/v1/starter_packs");
    client_->send(packs).then(this, [this, generation](const network::Result<network::Response>& r) {
        if (generation != generation_) {
            return;
        }
        if (r) {
            for (const QJsonValue& v : r->array()) {
                const QJsonObject o = v.toObject();
                const QString slug = o.value(u"id").toString();
                if (slug.isEmpty() || o.value(u"size").toInt() == 0) {
                    continue;
                }
                packs_.append(QVariantMap{{QStringLiteral("slug"), slug},
                                          {QStringLiteral("name"), o.value(u"name").toString()},
                                          {QStringLiteral("detail"), o.value(u"description").toString()},
                                          {QStringLiteral("size"), o.value(u"size").toInt()},
                                          {QStringLiteral("state"), QString()}});
            }
        }
        finishedOne();
    });
}

void GettingStartedController::toggleTag(const QString& name)
{
    const auto set = [this](const QString& tag, bool on) {
        for (QVariant& v : tags_) {
            QVariantMap t = v.toMap();
            if (t.value(QStringLiteral("name")).toString() == tag) {
                t[QStringLiteral("followed")] = on;
                v = t;
            }
        }
        Q_EMIT changed();
    };
    for (const QVariant& v : std::as_const(tags_)) {
        const QVariantMap t = v.toMap();
        if (t.value(QStringLiteral("name")).toString() != name || client_ == nullptr) {
            continue;
        }
        const bool on = !t.value(QStringLiteral("followed")).toBool();
        set(name, on);
        const int generation = generation_;
        client_->send(Endpoint::discovery::followTag(name, on))
            .then(this, [this, generation, name, on, set](const network::Result<network::Response>& r) {
                if (generation != generation_) {
                    return;
                }
                if (r) {
                    followed_ = true;
                    return;
                }
                set(name, !on);
                Q_EMIT actionFailed(on ? tr("Couldn't follow #%1").arg(name)
                                       : tr("Couldn't unfollow #%1").arg(name));
            });
        return;
    }
}

void GettingStartedController::setPackState(const QString& slug, const QString& state)
{
    for (QVariant& v : packs_) {
        QVariantMap p = v.toMap();
        if (p.value(QStringLiteral("slug")).toString() == slug) {
            p[QStringLiteral("state")] = state;
            v = p;
        }
    }
    Q_EMIT changed();
}

void GettingStartedController::followPack(const QString& slug)
{
    if (client_ == nullptr || slug.isEmpty()) {
        return;
    }
    setPackState(slug, QStringLiteral("busy"));
    Endpoint follow;
    follow.method = Endpoint::Method::Post;
    follow.path = QStringLiteral("api/v1/starter_packs/%1/follow").arg(slug);
    follow.scope = QStringLiteral("write:follows");
    // Members this server has not met yet are fetched before it answers.
    follow.timeoutMs = 120'000;
    const int generation = generation_;
    client_->send(follow).then(this, [this, generation, slug](const network::Result<network::Response>& r) {
        if (generation != generation_) {
            return;
        }
        if (!r) {
            setPackState(slug, {});
            Q_EMIT actionFailed(tr("Couldn't follow this starter pack."));
            return;
        }
        followed_ = true;
        setPackState(slug, QStringLiteral("done"));
    });
}

}  // namespace aloha::ui
