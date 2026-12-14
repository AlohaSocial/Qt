// SPDX-License-Identifier: MIT
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/NotificationModel.h"

namespace aloha::ui {

QString relativeTime(const QDateTime&, const QDateTime&);   // TimelineModel.cpp

namespace {


/// 05 §7 — "Alice, Bob and 34 others favourited your post". The verb is the
/// notification's, and the subject collapses once a group is large.
QString summarise(const models::Notification& n)
{
    const QString who = n.sampleAccounts.isEmpty()
                            ? QObject::tr("Someone")
                            : n.sampleAccounts.front().bestName();
    const int others = n.groupCount - 1;

    QString subject = who;
    if (others == 1 && n.sampleAccounts.size() > 1) {
        subject = QObject::tr("%1 and %2").arg(who, n.sampleAccounts.at(1).bestName());
    } else if (others > 1) {
        subject = QObject::tr("%1 and %n others", nullptr, others).arg(who);
    }

    switch (n.kind) {
    case models::NotificationKind::Favourite:
        return QObject::tr("%1 favourited your post").arg(subject);
    case models::NotificationKind::Reblog:
        return QObject::tr("%1 boosted your post").arg(subject);
    case models::NotificationKind::Follow:
        return QObject::tr("%1 followed you").arg(subject);
    case models::NotificationKind::FollowRequest:
        return QObject::tr("%1 asked to follow you").arg(subject);
    case models::NotificationKind::Mention:
        return QObject::tr("%1 mentioned you").arg(subject);
    case models::NotificationKind::Poll:
        return QObject::tr("A poll you took part in has ended");
    case models::NotificationKind::Status:
        return QObject::tr("%1 posted").arg(subject);
    case models::NotificationKind::Update:
        return QObject::tr("%1 edited a post").arg(subject);
    case models::NotificationKind::ModerationWarning:
        return QObject::tr("A moderator has sent you a warning");
    case models::NotificationKind::SeveredRelationships:
        return QObject::tr("Some of your follows were severed");
    case models::NotificationKind::AdminSignUp:
        return QObject::tr("%1 signed up").arg(subject);
    case models::NotificationKind::AdminReport:
        return QObject::tr("A new report was filed");
    case models::NotificationKind::Unknown:
        break;
    }
    // 04 §2 rule 3 — an unknown kind renders as a generic row rather than
    // disappearing.
    return QObject::tr("%1 did something").arg(subject);
}

QString glyphFor(models::NotificationKind kind)
{
    switch (kind) {
    case models::NotificationKind::Favourite:     return QStringLiteral("★");
    case models::NotificationKind::Reblog:        return QStringLiteral("↻");
    case models::NotificationKind::Follow:
    case models::NotificationKind::FollowRequest: return QStringLiteral("+");
    case models::NotificationKind::Mention:       return QStringLiteral("@");
    case models::NotificationKind::Poll:          return QStringLiteral("▤");
    default:                                      return QStringLiteral("•");
    }
}

/// The tint names map to 05 §3's roles; boost green, favourite amber and
/// bookmark violet carry meaning and never move.
QString tintFor(models::NotificationKind kind)
{
    switch (kind) {
    case models::NotificationKind::Favourite: return QStringLiteral("favourite");
    case models::NotificationKind::Reblog:    return QStringLiteral("boost");
    case models::NotificationKind::Mention:   return QStringLiteral("accent");
    default:                                  return QStringLiteral("secondary");
    }
}

}  // namespace

NotificationModel::NotificationModel(QObject* parent) : QAbstractListModel(parent) {}

int NotificationModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> NotificationModel::roleNames() const
{
    return {
        {IdRole, "notificationId"},
        {KindRole, "kind"},
        {SummaryRole, "summary"},
        {AuthorNameRole, "authorName"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {AvatarUrlRole, "avatarUrl"},
        {TimeAgoRole, "timeAgo"},
        {GroupCountRole, "groupCount"},
        {StatusExcerptRole, "statusExcerpt"},
        {StatusIdRole, "statusId"},
        {GlyphRole, "glyph"},
        {TintRole, "tint"},
    };
}

QVariant NotificationModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    const models::Notification& n = row.notification;
    const models::Account* account = n.primaryAccount();

    switch (role) {
    case IdRole:      return n.id;
    case KindRole:    return models::notificationKindToString(n.kind);
    case SummaryRole: return row.summary;
    case AuthorNameRole:
        return account != nullptr ? account->bestName() : QString{};
    case AvatarInitialsRole: return row.initials;
    case AvatarHueRole:      return row.hue;
    case AvatarUrlRole:
        return (account != nullptr && account->avatar) ? account->avatar->toString()
                                                       : QString{};
    case TimeAgoRole:
        return relativeTime(n.createdAt.value_or(QDateTime()),
                            QDateTime::currentDateTimeUtc());
    case GroupCountRole:     return n.groupCount;
    case StatusExcerptRole:  return row.excerpt;
    case StatusIdRole:       return n.status ? n.status->id : QString{};
    case GlyphRole:          return glyphFor(n.kind);
    case TintRole:           return tintFor(n.kind);
    default:                 return {};
    }
}

QStringList NotificationModel::filterNames()
{
    return {QObject::tr("All"),       QObject::tr("Mentions"),
            QObject::tr("Boosts"),    QObject::tr("Favourites"),
            QObject::tr("Follows"),   QObject::tr("Polls"),
            QObject::tr("Updates")};
}

QStringList NotificationModel::typesFor(const QString& filter)
{
    // Backed by types/exclude_types on the wire — 05 §7.
    static const QHash<QString, QStringList> map{
        {QStringLiteral("Mentions"),   {QStringLiteral("mention")}},
        {QStringLiteral("Boosts"),     {QStringLiteral("reblog")}},
        {QStringLiteral("Favourites"), {QStringLiteral("favourite")}},
        {QStringLiteral("Follows"),    {QStringLiteral("follow"),
                                        QStringLiteral("follow_request")}},
        {QStringLiteral("Polls"),      {QStringLiteral("poll")}},
        {QStringLiteral("Updates"),    {QStringLiteral("update")}},
    };
    return map.value(filter);
}

void NotificationModel::setFilter(const QString& value)
{
    if (filter_ == value) {
        return;
    }
    filter_ = value;
    Q_EMIT filterChanged();
    rebuild();
}

void NotificationModel::setNotifications(QList<models::Notification> notifications)
{
    source_ = std::move(notifications);
    rebuild();
}

void NotificationModel::rebuild()
{
    const QStringList wanted = typesFor(filter_);

    beginResetModel();
    rows_.clear();
    rows_.reserve(source_.size());
    for (const models::Notification& n : source_) {
        if (!wanted.isEmpty() && !wanted.contains(models::notificationKindToString(n.kind))) {
            continue;
        }
        Row row;
        row.notification = n;
        row.summary = summarise(n);
        if (n.status) {
            row.excerpt = html::Parser::parseStatus(*n.status).plain.left(160);
        }
        if (const models::Account* a = n.primaryAccount(); a != nullptr) {
            row.initials = avatarInitials(*a);
            row.hue = static_cast<int>(qHash(a->acct) % 360u);
        }
        rows_.push_back(std::move(row));
    }
    endResetModel();
    Q_EMIT countChanged();
}

void NotificationModel::setUnread(int value)
{
    if (unread_ == value) {
        return;
    }
    unread_ = value;
    Q_EMIT unreadChanged();
}

}  // namespace aloha::ui
