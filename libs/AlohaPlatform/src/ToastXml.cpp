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

/// The buttons, and the field of the one that takes text with its Send button
/// beside it. A press comes back with the action's id as its argument.
QString actionsXml(const QList<NotificationAction>& actions)
{
    QString inputs;
    QString buttons;
    // Windows draws five and refuses a toast with more.
    for (const NotificationAction& a : actions.first(qMin(actions.size(), qsizetype(5)))) {
        const QString id = xmlText(a.id);
        QString title = a.title;
        QString field;
        if (a.textInput) {
            inputs += QStringLiteral("<input id=\"") + id
                + QStringLiteral("\" type=\"text\" placeHolderContent=\"") + xmlText(a.placeholder)
                + QStringLiteral("\"/>");
            field = QStringLiteral(" hint-inputId=\"") + id + u'"';
            if (!a.sendTitle.isEmpty()) {
                title = a.sendTitle;
            }
        }
        buttons += QStringLiteral("<action content=\"") + xmlText(title)
            + QStringLiteral("\" arguments=\"") + id + u'"' + field + QStringLiteral("/>");
    }
    return buttons.isEmpty() ? QString()
                             : QStringLiteral("<actions>") + inputs + buttons + QStringLiteral("</actions>");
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
        + QStringLiteral("</binding></visual>") + actionsXml(n.actions)
        + (n.urgent ? QString() : QStringLiteral("<audio silent=\"true\"/>"))
        + QStringLiteral("</toast>");
}

QString toastTag(const QString& key)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
}

}  // namespace aloha::platform
