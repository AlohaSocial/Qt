// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/EventCalendar.h"

#include <QDateTime>
#include <QStringList>

namespace aloha::ui {

QString eventCalendar(const models::Status& s)
{
    if (!s.event || !s.event->start) {
        return {};
    }
    const models::StatusEvent& e = *s.event;
    // RFC 5545: CRLF lines, commas, semicolons and backslashes escaped.
    const auto escape = [](QString text) {
        text.replace(u'\\', QStringLiteral("\\\\"));
        text.replace(u';', QStringLiteral("\\;"));
        text.replace(u',', QStringLiteral("\\,"));
        text.replace(u'\n', QStringLiteral("\\n"));
        return text;
    };
    const auto stamp = [](const QDateTime& t) {
        return t.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    };
    QStringList lines{QStringLiteral("BEGIN:VCALENDAR"), QStringLiteral("VERSION:2.0"),
                      QStringLiteral("PRODID:-//Aloha Social//Desktop//EN"),
                      QStringLiteral("BEGIN:VEVENT"),
                      QStringLiteral("UID:%1").arg(escape(s.uri.isEmpty() ? s.id : s.uri)),
                      QStringLiteral("DTSTAMP:%1").arg(stamp(QDateTime::currentDateTimeUtc())),
                      QStringLiteral("DTSTART:%1").arg(stamp(*e.start))};
    if (e.end) {
        lines << QStringLiteral("DTEND:%1").arg(stamp(*e.end));
    }
    lines << QStringLiteral("SUMMARY:%1").arg(escape(e.name.isEmpty() ? s.account.bestName() : e.name));
    if (!e.location.isEmpty()) {
        lines << QStringLiteral("LOCATION:%1").arg(escape(e.location));
    }
    if (s.url) {
        lines << QStringLiteral("URL:%1").arg(s.url->toString());
    }
    if (e.status == QLatin1String("cancelled")) {
        lines << QStringLiteral("STATUS:CANCELLED");
    } else if (e.status == QLatin1String("tentative")) {
        lines << QStringLiteral("STATUS:TENTATIVE");
    }
    lines << QStringLiteral("END:VEVENT") << QStringLiteral("END:VCALENDAR");
    return lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

}  // namespace aloha::ui
