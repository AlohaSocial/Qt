// SPDX-License-Identifier: MIT
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/ThreadModel.h"

#include <QHash>

namespace aloha::ui {

QString relativeTime(const QDateTime&, const QDateTime&);   // TimelineModel.cpp
QString compactCount(int);


ThreadModel::ThreadModel(QObject* parent) : QAbstractListModel(parent) {}

int ThreadModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> ThreadModel::roleNames() const
{
    return {
        {IdRole, "statusId"},
        {AuthorNameRole, "authorName"},
        {HandleRole, "handle"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {AvatarUrlRole, "avatarUrl"},
        {TimeAgoRole, "timeAgo"},
        {ContentStyledRole, "contentStyled"},
        {ContentPlainRole, "contentPlain"},
        {SpoilerTextRole, "spoilerText"},
        {HasContentWarningRole, "hasContentWarning"},
        {DepthRole, "depth"},
        {IsFocusedRole, "isFocused"},
        {IsAncestorRole, "isAncestor"},
        {RepliesCountRole, "repliesCount"},
        {ReblogsCountRole, "reblogsCount"},
        {FavouritesCountRole, "favouritesCount"},
        {FavouritedRole, "favourited"},
        {RebloggedRole, "reblogged"},
        {AttachmentCountRole, "attachmentCount"},
        {AttachmentUrlRole, "attachmentUrl"},
        {AttachmentBlurHashRole, "attachmentBlurHash"},
        {AttachmentAspectRole, "attachmentAspect"},
    };
}

QVariant ThreadModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    const models::Status& s = row.status;

    switch (role) {
    case IdRole:             return s.id;
    case AuthorNameRole:     return s.account.bestName();
    case HandleRole:         return u'@' + s.account.acct;
    case AvatarInitialsRole: return row.initials;
    case AvatarHueRole:      return row.hue;
    case AvatarUrlRole:      return s.account.avatar ? s.account.avatar->toString()
                                                     : QString{};
    case TimeAgoRole:
        return relativeTime(s.createdAt.value_or(QDateTime()),
                            QDateTime::currentDateTimeUtc());
    case ContentStyledRole:  return row.rich.styled;
    case ContentPlainRole:   return row.rich.plain;
    case SpoilerTextRole:    return s.spoilerText;
    case HasContentWarningRole: return s.hasContentWarning();
    case DepthRole:          return row.depth;
    case IsFocusedRole:      return row.focused;
    case IsAncestorRole:     return row.ancestor;
    case RepliesCountRole:   return compactCount(s.repliesCount);
    case ReblogsCountRole:   return compactCount(s.reblogsCount);
    case FavouritesCountRole:return compactCount(s.favouritesCount);
    case FavouritedRole:     return s.favourited;
    case RebloggedRole:      return s.reblogged;
    case AttachmentCountRole:return static_cast<int>(s.attachments.size());
    case AttachmentUrlRole:
        if (s.attachments.isEmpty()) {
            return QString{};
        } else {
            const auto& a = s.attachments.front();
            return a.kind == models::AttachmentKind::Image
                       ? a.url.toString()
                       : (a.previewUrl ? a.previewUrl->toString() : QString{});
        }
    case AttachmentBlurHashRole:
        return s.attachments.isEmpty() ? QString{} : s.attachments.front().blurhash;
    case AttachmentAspectRole:
        return s.attachments.isEmpty()
                   ? 4.0 / 3.0
                   : s.attachments.front().original.effectiveAspect().value_or(4.0 / 3.0);
    default: return {};
    }
}

ThreadModel::Row ThreadModel::makeRow(const models::Status& source, int depth,
                                      bool focused, bool ancestor) const
{
    Row row;
    row.status   = source.displayed();
    row.rich     = html::Parser::parseStatus(row.status);
    row.initials = avatarInitials(row.status.account);
    row.hue      = static_cast<int>(qHash(row.status.account.acct) % 360u);
    row.depth    = std::min(depth, kMaxDepth);
    row.focused  = focused;
    row.ancestor = ancestor;
    return row;
}

void ThreadModel::setThread(const models::Status& focused,
                            const QList<models::Status>& ancestors,
                            const QList<models::Status>& descendants)
{
    beginResetModel();
    rows_.clear();
    rows_.reserve(ancestors.size() + descendants.size() + 1);

    // Ancestors arrive oldest-first and are rendered flat: the chain above a
    // post is a chain, not a tree.
    for (const models::Status& a : ancestors) {
        rows_.push_back(makeRow(a, 0, false, true));
    }

    focusedRow_ = static_cast<int>(rows_.size());
    rows_.push_back(makeRow(focused, 0, true, false));

    // Descendants are a tree. Depth is derived from in_reply_to_id rather
    // than from arrival order, because the server returns them flat.
    QHash<QString, int> depthById;
    depthById.insert(focused.id, 0);
    for (const models::Status& d : descendants) {
        int depth = 1;
        if (d.inReplyToId) {
            const auto parent = depthById.constFind(*d.inReplyToId);
            depth = parent == depthById.constEnd() ? 1 : *parent + 1;
        }
        depthById.insert(d.id, depth);
        rows_.push_back(makeRow(d, depth, false, false));
    }

    endResetModel();
    Q_EMIT countChanged();
}

QString ThreadModel::focusedStatusId() const
{
    if (focusedRow_ < 0 || focusedRow_ >= rows_.size()) {
        return {};
    }
    return rows_.at(focusedRow_).status.id;
}

std::optional<models::Status> ThreadModel::focusedStatus() const
{
    if (focusedRow_ < 0 || focusedRow_ >= rows_.size()) {
        return std::nullopt;
    }
    return rows_.at(focusedRow_).status;
}

std::optional<models::Status> ThreadModel::statusById(const QString& id) const
{
    for (const Row& row : rows_) {
        if (row.status.id == id) {
            return row.status;
        }
    }
    return std::nullopt;
}

bool ThreadModel::setInteraction(const QString& statusId,
                                 TimelineModel::Interaction which, bool on)
{
    bool found = false;
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        models::Status& s = rows_[i].status;
        if (s.id != statusId) {
            continue;
        }
        found = true;
        bool* flag = &s.bookmarked;
        int* count = nullptr;
        QList<int> roles;
        switch (which) {
        case TimelineModel::Interaction::Favourite:
            flag = &s.favourited;
            count = &s.favouritesCount;
            roles = {FavouritedRole, FavouritesCountRole};
            break;
        case TimelineModel::Interaction::Boost:
            flag = &s.reblogged;
            count = &s.reblogsCount;
            roles = {RebloggedRole, ReblogsCountRole};
            break;
        case TimelineModel::Interaction::Bookmark:
            break;
        }
        if (*flag == on) {
            continue;
        }
        *flag = on;
        if (count != nullptr) {
            *count = std::max(0, *count + (on ? 1 : -1));
        }
        if (!roles.isEmpty()) {
            const QModelIndex idx = index(static_cast<int>(i));
            Q_EMIT dataChanged(idx, idx, roles);
        }
    }
    return found;
}

void ThreadModel::clear()
{
    beginResetModel();
    rows_.clear();
    focusedRow_ = 0;
    endResetModel();
    Q_EMIT countChanged();
}

void ThreadModel::setLoading(bool value)
{
    if (loading_ == value) {
        return;
    }
    loading_ = value;
    if (value) {
        error_.clear();
    }
    Q_EMIT loadingChanged();
}

void ThreadModel::setError(const QString& message)
{
    error_ = message;
    loading_ = false;
    Q_EMIT loadingChanged();
}

}  // namespace aloha::ui
