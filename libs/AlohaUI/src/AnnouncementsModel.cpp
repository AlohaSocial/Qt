// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AnnouncementsModel.h"

#include "aloha/ui/ReplyGuard.h"

#include "aloha/html/Parser.h"
#include "aloha/network/Endpoint.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>
#include <QLocale>
#include <QVariantMap>

namespace aloha::ui {

AnnouncementsModel::AnnouncementsModel(QObject* parent) : QAbstractListModel(parent) {}

int AnnouncementsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(shown_.size());
}

QHash<int, QByteArray> AnnouncementsModel::roleNames() const
{
    return {{IdRole, "announcementId"},
            {ContentStyledRole, "contentStyled"},
            {ReadRole, "read"},
            {MetaRole, "meta"},
            {ReactionsRole, "reactions"}};
}

QVariant AnnouncementsModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= shown_.size()) {
        return {};
    }
    const models::Announcement& a = all_.at(shown_.at(index.row()));
    switch (role) {
    case IdRole:
        return a.id;
    case ContentStyledRole:
        return html::Parser::parse(a.content).styledWithAddresses();
    case ReadRole:
        return a.read;
    case MetaRole:
        return a.endsAt ? tr("Until %1").arg(absoluteTime(*a.endsAt)) : QString();
    case ReactionsRole: {
        QVariantList out;
        for (const models::AnnouncementReaction& r : a.reactions) {
            out.append(QVariantMap{{QStringLiteral("name"), r.name},
                                   {QStringLiteral("count"), r.count},
                                   {QStringLiteral("me"), r.me},
                                   {QStringLiteral("url"),
                                    r.url ? r.url->toString() : QString()}});
        }
        return out;
    }
    default:
        return {};
    }
}

void AnnouncementsModel::setClient(network::ApiClient* client)
{
    client_ = client;
}

int AnnouncementsModel::unreadCount() const
{
    return static_cast<int>(std::count_if(all_.cbegin(), all_.cend(),
                                          [](const auto& a) { return !a.read; }));
}

bool AnnouncementsModel::hasRead() const
{
    return std::any_of(all_.cbegin(), all_.cend(), [](const auto& a) { return a.read; });
}

void AnnouncementsModel::setShowRead(bool show)
{
    if (showRead_ == show) {
        return;
    }
    showRead_ = show;
    rebuild();
}

void AnnouncementsModel::setAnnouncements(QList<models::Announcement> list)
{
    all_ = std::move(list);
    rebuild();
}

void AnnouncementsModel::rebuild()
{
    beginResetModel();
    shown_.clear();
    for (qsizetype i = 0; i < all_.size(); ++i) {
        if (showRead_ || !all_.at(i).read) {
            shown_.append(static_cast<int>(i));
        }
    }
    endResetModel();
    Q_EMIT changed();
}

void AnnouncementsModel::clear()
{
    ++generation_;
    showRead_ = false;
    setAnnouncements({});
}

void AnnouncementsModel::refresh()
{
    if (client_ == nullptr) {
        return;
    }
    const int generation = ++generation_;
    client_->send(network::Endpoint::announcements::list())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            // A server without announcements (a 404) has none to show; any
            // other failure keeps what was there.
            if (!r) {
                if (r.error().httpStatus == 404) {
                    setAnnouncements({});
                }
                return;
            }
            setAnnouncements(
                models::lossyArray<models::Announcement>(r->json().array()));
        });
}

models::Announcement* AnnouncementsModel::find(const QString& id)
{
    for (models::Announcement& a : all_) {
        if (a.id == id) {
            return &a;
        }
    }
    return nullptr;
}

void AnnouncementsModel::dismiss(const QString& id)
{
    models::Announcement* a = find(id);
    if (a == nullptr || client_ == nullptr) {
        return;
    }
    a->read = true;
    rebuild();
    client_->send(network::Endpoint::announcements::dismiss(id))
        .then(this, whileCurrent(generation_, [this, id](const network::Result<network::Response>& r) {
            if (r) {
                return;
            }
            if (models::Announcement* again = find(id)) {
                again->read = false;
                rebuild();
            }
            Q_EMIT failed(tr("The announcement couldn't be marked as read."));
        }));
}

void AnnouncementsModel::toggleReaction(const QString& id, const QString& emoji)
{
    models::Announcement* a = find(id);
    if (a == nullptr || client_ == nullptr || emoji.isEmpty()) {
        return;
    }
    auto it = std::find_if(a->reactions.begin(), a->reactions.end(),
                           [&emoji](const auto& r) { return r.name == emoji; });
    const bool adding = it == a->reactions.end() || !it->me;
    const auto apply = [this, id, emoji](bool add) {
        models::Announcement* target = find(id);
        if (target == nullptr) {
            return;
        }
        auto r = std::find_if(target->reactions.begin(), target->reactions.end(),
                              [&emoji](const auto& x) { return x.name == emoji; });
        if (add) {
            if (r == target->reactions.end()) {
                target->reactions.append({emoji, 1, true, std::nullopt});
            } else if (!r->me) {
                r->me = true;
                ++r->count;
            }
        } else if (r != target->reactions.end() && r->me) {
            r->me = false;
            if (--r->count <= 0) {
                target->reactions.erase(r);
            }
        }
        const qsizetype at = target - all_.data();
        const int row = static_cast<int>(shown_.indexOf(static_cast<int>(at)));
        if (row >= 0) {
            Q_EMIT dataChanged(index(row), index(row), {ReactionsRole});
        }
    };
    apply(adding);
    const network::Endpoint endpoint =
        adding ? network::Endpoint::announcements::addReaction(id, emoji)
               : network::Endpoint::announcements::removeReaction(id, emoji);
    client_->send(endpoint).then(this, whileCurrent(generation_, [this, apply, adding](
                                           const network::Result<network::Response>& r) {
        if (!r) {
            apply(!adding);
            Q_EMIT failed(tr("The reaction couldn't be saved."));
        }
    }));
}

QStringList AnnouncementsModel::defaultReactions()
{
    return {QStringLiteral("\U0001F44D"), QStringLiteral("❤️"),
            QStringLiteral("\U0001F389"), QStringLiteral("\U0001F440"),
            QStringLiteral("\U0001F622")};
}

}  // namespace aloha::ui
