// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/LinkHeader.h"

#include <QByteArray>

namespace aloha::network {

LinkHeader LinkHeader::parse(QByteArrayView value)
{
    LinkHeader out;
    if (value.isEmpty()) {
        return out;
    }

    qsizetype i = 0;
    const qsizetype n = value.size();

    while (i < n) {
        // Each entry is <uri>; param=value; param=value
        while (i < n && (value[i] == ' ' || value[i] == ',' || value[i] == '\t')) {
            ++i;
        }
        if (i >= n || value[i] != '<') {
            // Not a form we understand. Skip to the next comma rather than
            // abandoning links that may follow.
            while (i < n && value[i] != ',') {
                ++i;
            }
            continue;
        }
        const qsizetype uriStart = ++i;
        while (i < n && value[i] != '>') {
            ++i;
        }
        if (i >= n) {
            break;   // unterminated <…>: malformed, stop
        }
        const QByteArray uri = value.sliced(uriStart, i - uriStart).toByteArray();
        ++i;   // past '>'

        QByteArray rel;
        // Parameters up to the next comma that is not inside quotes.
        while (i < n && value[i] != ',') {
            if (value[i] != ';') {
                ++i;
                continue;
            }
            ++i;
            while (i < n && (value[i] == ' ' || value[i] == '\t')) {
                ++i;
            }
            const qsizetype keyStart = i;
            while (i < n && value[i] != '=' && value[i] != ';' && value[i] != ',') {
                ++i;
            }
            const QByteArray key =
                value.sliced(keyStart, i - keyStart).toByteArray().trimmed();
            if (i >= n || value[i] != '=') {
                continue;
            }
            ++i;   // past '='
            // RFC 8288 permits whitespace either side of '='. Without this
            // skip, rel = "next" reads its value as the quoted string
            // including the quotes, and then matches nothing.
            while (i < n && (value[i] == ' ' || value[i] == '\t')) {
                ++i;
            }
            QByteArray val;
            if (i < n && value[i] == '"') {
                const qsizetype valStart = ++i;
                while (i < n && value[i] != '"') {
                    ++i;
                }
                val = value.sliced(valStart, i - valStart).toByteArray();
                if (i < n) {
                    ++i;
                }
            } else {
                const qsizetype valStart = i;
                while (i < n && value[i] != ';' && value[i] != ',') {
                    ++i;
                }
                val = value.sliced(valStart, i - valStart).toByteArray().trimmed();
                // Defensive: a quoted value that reached the unquoted branch
                // through some other malformation still loses its quotes.
                if (val.size() >= 2 && val.startsWith('"') && val.endsWith('"')) {
                    val = val.sliced(1, val.size() - 2);
                }
            }
            if (key.compare("rel", Qt::CaseInsensitive) == 0) {
                rel = val.toLower();
            }
        }

        const QUrl url = QUrl::fromEncoded(uri);
        if (url.isValid()) {
            // rel may carry several space-separated values.
            for (const QByteArray& token : rel.split(' ')) {
                if (token == "next" && !out.next) {
                    out.next = url;
                } else if (token == "prev" && !out.prev) {
                    out.prev = url;
                }
            }
        }
    }
    return out;
}

}  // namespace aloha::network
