// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/ComposerText.h"

#include <QRandomGenerator>
#include <QRegularExpression>

namespace aloha::models {
namespace {

/// Matches what Mastodon counts as a link. Deliberately permissive: counting
/// one character too few is a post the server refuses.
const QRegularExpression& urlPattern()
{
    static const QRegularExpression re(
        QStringLiteral(R"((?:https?://)[^\s<]+)"),
        QRegularExpression::CaseInsensitiveOption);
    return re;
}

/// A command is only a command at the start of a line or after a space, so a
/// link containing /dice is left alone — 07 §2.
bool isCommandBoundary(const QString& text, qsizetype index)
{
    return index == 0 || text.at(index - 1) == u'\n' || text.at(index - 1) == u' ';
}

int rollDice(int sides)
{
    return QRandomGenerator::system()->bounded(1, sides + 1);
}

}  // namespace

int ComposerText::characterCount(const QString& body, const QString& spoiler,
                                 const ServerLimits& limits)
{
    int count = spoiler.length();
    qsizetype consumed = 0;
    int urls = 0;

    auto it = urlPattern().globalMatch(body);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        consumed += m.capturedLength();
        ++urls;
    }
    count += static_cast<int>(body.length() - consumed);
    count += urls * limits.charactersReservedPerUrl;
    return count;
}

QStringList ComposerText::pendingGames(const QString& body)
{
    QStringList found;
    static const QStringList commands{QStringLiteral("/dice"),
                                      QStringLiteral("/flip"),
                                      QStringLiteral("/pick")};
    for (const QString& command : commands) {
        qsizetype at = body.indexOf(command);
        while (at >= 0) {
            if (isCommandBoundary(body, at)) {
                found.append(command);
                break;
            }
            at = body.indexOf(command, at + 1);
        }
    }
    return found;
}

QString ComposerText::playGames(const QString& body)
{
    QString out = body;

    // --- /dice [sides] ----------------------------------------------------
    {
        static const QRegularExpression re(QStringLiteral(R"(/dice(?:\s+(\d+))?)"));
        qsizetype from = 0;
        while (true) {
            const QRegularExpressionMatch m = re.match(out, from);
            if (!m.hasMatch()) {
                break;
            }
            if (!isCommandBoundary(out, m.capturedStart())) {
                from = m.capturedEnd();
                continue;
            }
            int sides = 6;
            if (m.capturedLength(1) > 0) {
                sides = std::clamp(m.captured(1).toInt(), kMinDiceSides, kMaxDiceSides);
            }
            const QString result = QStringLiteral("🎲 %1").arg(rollDice(sides));
            out.replace(m.capturedStart(), m.capturedLength(), result);
            from = m.capturedStart() + result.length();
        }
    }

    // --- /flip ------------------------------------------------------------
    {
        static const QRegularExpression re(QStringLiteral(R"(/flip)"));
        qsizetype from = 0;
        while (true) {
            const QRegularExpressionMatch m = re.match(out, from);
            if (!m.hasMatch()) {
                break;
            }
            if (!isCommandBoundary(out, m.capturedStart())) {
                from = m.capturedEnd();
                continue;
            }
            const QString result =
                QRandomGenerator::system()->bounded(2) == 0
                    ? QStringLiteral("🪙 heads") : QStringLiteral("🪙 tails");
            out.replace(m.capturedStart(), m.capturedLength(), result);
            from = m.capturedStart() + result.length();
        }
    }

    // --- /pick a, b, c  |  /pick a or b -----------------------------------
    {
        static const QRegularExpression re(QStringLiteral(R"(/pick[ \t]+([^\n]+))"));
        qsizetype from = 0;
        while (true) {
            const QRegularExpressionMatch m = re.match(out, from);
            if (!m.hasMatch()) {
                break;
            }
            if (!isCommandBoundary(out, m.capturedStart())) {
                from = m.capturedEnd();
                continue;
            }
            const QString list = m.captured(1);
            QStringList options = list.contains(u',')
                ? list.split(u',', Qt::SkipEmptyParts)
                : list.split(QStringLiteral(" or "), Qt::SkipEmptyParts);
            for (QString& option : options) {
                option = option.trimmed();
            }
            options.removeAll(QString());
            if (options.size() > kMaxPickOptions) {
                options = options.mid(0, kMaxPickOptions);
            }
            // Not a game with fewer than two: the command is left as written.
            if (options.size() < 2) {
                from = m.capturedEnd();
                continue;
            }
            const QString chosen =
                options.at(QRandomGenerator::system()->bounded(options.size()));
            const QString result = QStringLiteral("🎯 %1").arg(chosen);
            out.replace(m.capturedStart(), m.capturedLength(), result);
            from = m.capturedStart() + result.length();
        }
    }
    return out;
}

}  // namespace aloha::models
