// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AvatarIdentity.h"

namespace aloha::ui {

QString avatarInitials(const models::Account& account)
{
    const QString name = account.bestName().trimmed();
    if (name.isEmpty()) {
        return QStringLiteral("?");
    }
    const QStringList parts = name.split(u' ', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return QStringLiteral("?");
    }
    QString out;
    out += parts.front().front().toUpper();
    if (parts.size() > 1) {
        out += parts.at(1).front().toUpper();
    }
    return out;
}

int avatarHue(const models::Account& account)
{
    return static_cast<int>(qHash(account.acct) % 360u);
}

}  // namespace aloha::ui
