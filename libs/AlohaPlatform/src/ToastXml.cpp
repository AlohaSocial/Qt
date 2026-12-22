// SPDX-License-Identifier: GPL-3.0-or-later
#include "ToastXml.h"

#include <QCryptographicHash>

namespace aloha::platform {
namespace {

// Names and posts come from strangers. Windows refuses the whole toast over
// one character XML 1.0 does not allow, so those go first.
QString xmlText(const QString& text)
{
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
            out += c;
            out += text.at(++i);
            continue;
        }
        const char16_t u = c.unicode();
        const bool allowed = (u >= 0x20 || u == u'\t' || u == u'\n' || u == u'\r')
            && !c.isSurrogate() && u != 0xFFFE && u != 0xFFFF;
        if (allowed) {
            out += c;
        }
    }
    return out.toHtmlEscaped();
}

}  // namespace

QString toastXml(const DesktopNotification& n)
{
    QString text = QStringLiteral("<text>") + xmlText(n.title) + QStringLiteral("</text>");
    if (!n.body.isEmpty()) {
        text += QStringLiteral("<text>") + xmlText(n.body) + QStringLiteral("</text>");
    }
    if (!n.subtitle.isEmpty()) {
        text += QStringLiteral("<text placement=\"attribution\">") + xmlText(n.subtitle)
            + QStringLiteral("</text>");
    }
    return QStringLiteral("<toast><visual><binding template=\"ToastGeneric\">") + text
        + QStringLiteral("</binding></visual>")
        + (n.urgent ? QString() : QStringLiteral("<audio silent=\"true\"/>"))
        + QStringLiteral("</toast>");
}

QString toastTag(const QString& key)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
}

}  // namespace aloha::platform
