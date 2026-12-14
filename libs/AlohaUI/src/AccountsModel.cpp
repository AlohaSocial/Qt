// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AccountsModel.h"

#include "aloha/ui/AvatarIdentity.h"

namespace aloha::ui {

AccountsModel::AccountsModel(QObject* parent) : QAbstractListModel(parent) {}

void AccountsModel::reload(store::AccountRepository* repository)
{
    const int before = count();
    beginResetModel();
    rows_ = repository != nullptr ? repository->all() : QList<store::StoredAccount>{};
    endResetModel();
    if (before != count()) {
        Q_EMIT countChanged();
    }
}

void AccountsModel::setActiveId(const QString& id)
{
    if (activeId_ == id) {
        return;
    }
    activeId_ = id;
    if (!rows_.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(count() - 1), {ActiveRole});
    }
}

QString AccountsModel::idAt(int row) const
{
    return row >= 0 && row < count() ? rows_.at(row).id : QString();
}

int AccountsModel::indexOf(const QString& id) const
{
    for (int i = 0; i < count(); ++i) {
        if (rows_.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

QVariantMap AccountsModel::get(int row) const
{
    QVariantMap out;
    if (row < 0 || row >= count()) {
        return out;
    }
    const QModelIndex at = index(row);
    const auto names = roleNames();
    for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
        out.insert(QString::fromLatin1(it.value()), data(at, it.key()));
    }
    return out;
}

QString AccountsModel::shortcutText(int row)
{
    if (row < 0 || row > 8) {
        return {};
    }
#if defined(Q_OS_MACOS)
    return QStringLiteral("⌃⌘%1").arg(row + 1);
#else
    return QStringLiteral("Ctrl+Shift+%1").arg(row + 1);
#endif
}

int AccountsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant AccountsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= count()) {
        return {};
    }
    const store::StoredAccount& a = rows_.at(index.row());
    // The monogram and its colour as everywhere else: from an Account.
    models::Account person;
    person.acct = a.handle;
    person.username = a.handle.section(u'@', 0, 0);
    person.displayName = a.displayName;
    switch (role) {
    case AccountIdRole:      return a.id;
    case HandleRole:         return u'@' + a.handle;
    case DisplayNameRole:    return a.displayName.isEmpty() ? person.username : a.displayName;
    case AvatarUrlRole:      return a.avatarUrl;
    case AvatarInitialsRole: return avatarInitials(person);
    case AvatarHueRole:      return avatarHue(person);
    case ExpiredRole:        return a.needsReauthentication;
    case ActiveRole:         return a.id == activeId_;
    case ShortcutRole:       return shortcutText(index.row());
    default:                 return {};
    }
}

QHash<int, QByteArray> AccountsModel::roleNames() const
{
    return {
        {AccountIdRole, "accountId"},
        {HandleRole, "handle"},
        {DisplayNameRole, "displayName"},
        {AvatarUrlRole, "avatarUrl"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {ExpiredRole, "expired"},
        {ActiveRole, "active"},
        {ShortcutRole, "shortcut"},
    };
}

}  // namespace aloha::ui
