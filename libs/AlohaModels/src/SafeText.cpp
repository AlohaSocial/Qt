// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/SafeText.h"

namespace aloha::models {

QString withoutBidiControls(QString text, BidiScope scope)
{
    text.removeIf([scope](QChar c) {
        const char16_t u = c.unicode();
        if (u == 0x202D || u == 0x202E) {
            return true;
        }
        if (scope == BidiScope::Overrides) {
            return false;
        }
        if ((u >= 0x202A && u <= 0x202C) || (u >= 0x2066 && u <= 0x2069)) {
            return true;
        }
        return scope == BidiScope::All && (u == 0x200E || u == 0x200F || u == 0x061C);
    });
    return text;
}

QString safeName(const QString& name)
{
    return withoutBidiControls(name, BidiScope::Controls).simplified();
}

bool isWebUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty()
           && (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http"));
}

}  // namespace aloha::models
