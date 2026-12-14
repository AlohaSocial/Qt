// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/html/RichText.h"

namespace aloha::html {

QString RichText::hrefForIndex(int i)
{
    return QStringLiteral("aloha:%1").arg(i);
}

int RichText::indexForHref(const QString& href)
{
    if (!href.startsWith(QLatin1String("aloha:"))) {
        return -1;
    }
    bool ok = false;
    const int i = QStringView{href}.sliced(6).toInt(&ok);
    return ok ? i : -1;
}

const LinkTarget* RichText::resolve(const QString& href) const
{
    const int i = indexForHref(href);
    if (i < 0 || i >= links.size()) {
        return nullptr;
    }
    return &links.at(i);
}

}  // namespace aloha::html
