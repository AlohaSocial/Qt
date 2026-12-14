// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/html/LinkSafety.h"

#include <QStringList>

namespace aloha::html {

LinkPermission linkPermission(const QUrl& url)
{
    if (!url.isValid()) {
        return LinkPermission::Never;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        return url.host().isEmpty() ? LinkPermission::Never : LinkPermission::Open;
    }
    static const QStringList never{
        QString(),                       // a relative link has no target here
        QStringLiteral("alohasocial"),   // the app's own: never driven by a post
        QStringLiteral("file"),
        QStringLiteral("javascript"),
        QStringLiteral("vbscript"),
        QStringLiteral("data"),
        QStringLiteral("blob"),
        QStringLiteral("about"),
        QStringLiteral("qrc"),
        QStringLiteral("filesystem"),
    };
    return never.contains(scheme) ? LinkPermission::Never : LinkPermission::Ask;
}

}  // namespace aloha::html
