// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G04, 03 §6 — every account signed in on this computer, in the order the
// person keeps them, for the account menu, Settings → Accounts and the
// ⌃⌘1–9 / Ctrl+Shift+1–9 shortcuts. An account whose sign-in expired stays
// listed, marked, until it signs in again or is removed.

#include "aloha/store/AccountRepository.h"

#include <QAbstractListModel>

namespace aloha::ui {

class AccountsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        AccountIdRole = Qt::UserRole + 1,
        HandleRole,
        DisplayNameRole,
        AvatarUrlRole,
        AvatarInitialsRole,
        AvatarHueRole,
        ExpiredRole,
        ActiveRole,
        /// The shortcut that switches to it, as the platform writes it
        /// ("⌃⌘1" on macOS, "Ctrl+Shift+1" elsewhere), for the first nine.
        ShortcutRole,
    };
    Q_ENUM(Role)

    explicit AccountsModel(QObject* parent = nullptr);

    /// Reads the list again from the repository; nothing without one.
    void reload(store::AccountRepository*);
    void setActiveId(const QString&);
    [[nodiscard]] QString activeId() const { return activeId_; }

    [[nodiscard]] int count() const { return static_cast<int>(rows_.size()); }
    [[nodiscard]] QList<store::StoredAccount> accounts() const { return rows_; }
    /// The local id at a row, or empty.
    Q_INVOKABLE [[nodiscard]] QString idAt(int row) const;
    Q_INVOKABLE [[nodiscard]] int indexOf(const QString& id) const;
    /// A row as {accountId, handle, displayName, avatarUrl, avatarInitials,
    /// avatarHue, expired, active, shortcut}, for menus built when opened.
    Q_INVOKABLE [[nodiscard]] QVariantMap get(int row) const;
    /// "⌃⌘1" on macOS, "Ctrl+Shift+1" elsewhere; empty past nine.
    [[nodiscard]] static QString shortcutText(int row);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void countChanged();

private:
    QList<store::StoredAccount> rows_;
    QString activeId_;
};

}  // namespace aloha::ui
