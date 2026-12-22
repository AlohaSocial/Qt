// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/VideoDetails.h"

#include "aloha/html/Parser.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace aloha::ui::video {

namespace {

struct Words {
    Q_DECLARE_TR_FUNCTIONS(VideoDetails)
};

QVariantMap chapter(double start, const QString& title)
{
    return {{QStringLiteral("start"), start}, {QStringLiteral("clock"), clock(start)}, {QStringLiteral("title"), title}};
}

/// A language code as its name in the reader's own words where Qt knows it.
QString languageName(const QString& code)
{
    const QLocale::Language language = QLocale::codeToLanguage(code.section(u'-', 0, 0));
    return code.size() > 3 && !code.contains(u'-') ? code
           : language == QLocale::AnyLanguage || language == QLocale::C ? code
                                                                        : QLocale::languageToString(language);
}

}  // namespace

std::optional<double> secondsIn(const QString& text)
{
    // The first unit is bounded too: descriptions come from other servers.
    static const QRegularExpression form(QStringLiteral("^(?:([0-9]{1,4}):)?([0-9]{1,4}):([0-9]{2})$"));
    const auto m = form.match(text);
    if (!m.hasMatch()) {
        return std::nullopt;
    }
    const bool hours = m.hasCaptured(1);
    const int minutes = m.captured(2).toInt();
    const int seconds = m.captured(3).toInt();
    if (seconds > 59 || (hours && (minutes > 59 || m.capturedLength(2) > 2))) {
        return std::nullopt;
    }
    return m.captured(1).toInt() * 3600.0 + minutes * 60.0 + seconds;
}

QString clock(double seconds)
{
    const qint64 total = std::isfinite(seconds) ? std::llround(std::clamp(seconds, 0.0, 999'999'999.0)) : 0;
    const QString last = QStringLiteral("%1").arg(total % 60, 2, 10, QLatin1Char('0'));
    const qint64 minutes = (total / 60) % 60;
    return total >= 3600
               ? QStringLiteral("%1:%2:%3").arg(total / 3600).arg(minutes, 2, 10, QLatin1Char('0')).arg(last)
               : QStringLiteral("%1:%2").arg(minutes).arg(last);
}

QVariantList chaptersIn(const QString& plainText)
{
    // "1:02 - Title", "1:02 – Title" and "1:02: Title" all mean the same.
    static const QRegularExpression line(QStringLiteral("^([0-9:]+)[\\s:•–—-]+(\\S.*)$"));
    QVariantList out;
    double last = -1;
    const QStringList lines = plainText.split(u'\n');
    for (const QString& each : lines) {
        const auto m = line.match(each.trimmed());
        QString stamp = m.captured(1);
        while (stamp.endsWith(u':')) {
            stamp.chop(1);
        }
        const auto start = secondsIn(stamp);
        // Chapters run forward; a time out of order is a mention.
        if (start && *start > last) {
            last = *start;
            out.append(chapter(*start, m.captured(2).trimmed().left(200)));
        }
    }
    return out.size() < 2 ? QVariantList{} : out;
}

QString withLinks(const QString& plainText)
{
    static const QRegularExpression address(QStringLiteral("https?://[^\\s<>\"]+[^\\s<>\".,;:!?)\\]']"));
    QString out;
    qsizetype from = 0;
    auto each = address.globalMatch(plainText);
    while (each.hasNext()) {
        const auto m = each.next();
        const QString url = m.captured().toHtmlEscaped();
        out += plainText.mid(from, m.capturedStart() - from).toHtmlEscaped();
        out += QStringLiteral("<a href=\"%1\">%1</a>").arg(url);
        from = m.capturedEnd();
    }
    out += plainText.mid(from).toHtmlEscaped();
    return out.replace(u'\n', QStringLiteral("<br>"));
}

QVariantMap details(const models::Status& status)
{
    const models::Status& post = status.displayed();
    const html::RichText text = html::Parser::parseStatus(post);
    const QVariantMap video = post.social.value(u"video").toObject().toVariantMap();
    const auto said = [&video](const char* key) { return video.value(QLatin1String(key)).toString().trimmed(); };
    const auto counted = [&video](const char* key) { return video.value(QLatin1String(key)).toInt(); };

    QStringList facts;
    if (const int views = counted("views"); views > 0) {
        facts << Words::tr("%n view(s)", nullptr, views);
    }
    if (const QString category = said("category"); !category.isEmpty()) {
        facts << category;
    }
    if (const QString language = said("language"); !language.isEmpty()) {
        facts << languageName(language);
    }
    if (const QString licence = said("licence"); !licence.isEmpty()) {
        facts << licence;
    }

    QVariantList chapters;
    for (const QVariant& each : video.value(QStringLiteral("chapters")).toList()) {
        const QVariantMap c = each.toMap();
        bool number = false;
        const double start = c.value(QStringLiteral("start")).toDouble(&number);
        if (number && start >= 0 && !c.value(QStringLiteral("title")).toString().isEmpty()) {
            chapters.append(chapter(start, c.value(QStringLiteral("title")).toString()));
        }
    }
    if (chapters.isEmpty()) {
        chapters = chaptersIn(text.plain);
    }
    const QString support = said("support");
    return {{QStringLiteral("title"), said("title")},
            {QStringLiteral("description"), text.styled},
            {QStringLiteral("facts"), facts},
            {QStringLiteral("chapters"), chapters},
            {QStringLiteral("support"), support.isEmpty() ? QString() : withLinks(support)}};
}

}  // namespace aloha::ui::video
