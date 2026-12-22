// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/html/RichText.h"

#include <QRegularExpression>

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

QString RichText::styledWithAddresses() const
{
    if (links.isEmpty()) {
        return styled;
    }
    // Text's own '<' and '"' never form a tag here: the parser escaped every
    // '<' that was not one of its own.
    static const QRegularExpression anchor(QStringLiteral("<a href=\"aloha:(\\d+)\">"));
    QString out;
    qsizetype last = 0;
    auto it = anchor.globalMatch(styled);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const LinkTarget* target = resolve(hrefForIndex(m.capturedView(1).toInt()));
        // Fully encoded, so no quote or bracket of the address closes the
        // attribute.
        QString address = target == nullptr ? QString()
                                            : target->url.toString(QUrl::FullyEncoded);
        address.replace(u'"', QLatin1String("%22"));
        out += QStringView{styled}.sliced(last, m.capturedStart() - last);
        out += QStringLiteral("<a href=\"%1\">").arg(address);
        last = m.capturedEnd();
    }
    out += QStringView{styled}.sliced(last);
    return out;
}

}  // namespace aloha::html
