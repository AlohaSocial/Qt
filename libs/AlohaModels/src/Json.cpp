// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Json.h"

#include "aloha/models/SafeText.h"

#include <QTimeZone>

namespace aloha::models {

bool isNewerId(const QString& a, const QString& b)
{
    if (a.size() != b.size()) {
        return a.size() > b.size();
    }
    return a > b;
}

QString readId(const QJsonValue& v)
{
    if (v.isString()) {
        return v.toString();
    }
    if (v.isDouble()) {
        // 04 §2 rule 4 — a numeric id, rendered losslessly.
        //
        // Qt 6 backs QJsonValue with QCborValue, which keeps an integral JSON
        // number as a qint64. toInteger() reaches it; toDouble() is what
        // loses it — 2^53+1 comes back as 2^53, so a Mastodon snowflake sent
        // as a number silently addresses the post next door. Nextcloud
        // Social's nids are small enough that nothing here would ever show
        // it, which is why the contract corpus carries a fixture past 2^53.
        //
        // An id is an integer by definition, so there is no other case to
        // handle: a non-integral number in this field is not an id.
        return QString::number(v.toInteger());
    }
    return {};
}

std::optional<QDateTime> readDateTime(const QJsonValue& v)
{
    if (v.isString()) {
        const QString s = v.toString();
        if (s.isEmpty()) {
            return std::nullopt;
        }
        QDateTime dt = QDateTime::fromString(s, Qt::ISODateWithMs);
        if (!dt.isValid()) {
            dt = QDateTime::fromString(s, Qt::ISODate);
        }
        if (dt.isValid()) {
            return dt.toUTC();
        }
        // Unix seconds as a string: /api/v1/instance/activity keys weeks so.
        bool ok = false;
        const qint64 secs = s.toLongLong(&ok);
        if (ok) {
            return QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
        }
        return std::nullopt;
    }
    if (v.isDouble()) {
        return QDateTime::fromSecsSinceEpoch(static_cast<qint64>(v.toDouble()),
                                             QTimeZone::UTC);
    }
    return std::nullopt;
}

std::optional<QUrl> readUrl(const QJsonValue& v)
{
    if (!v.isString()) {
        return std::nullopt;
    }
    const QString s = v.toString();
    if (s.isEmpty()) {
        return std::nullopt;  // "" means absent; see 04 §2 rule 2.
    }
    const QUrl url(s);
    if (!url.isValid()) {
        return std::nullopt;
    }
    return url;
}

std::optional<QUrl> readMediaUrl(const QJsonValue& v)
{
    std::optional<QUrl> url = readUrl(v);
    return url && isWebUrl(*url) ? url : std::nullopt;
}

QString readString(const QJsonValue& v, QString fallback)
{
    return v.isString() ? v.toString() : std::move(fallback);
}

bool readBool(const QJsonValue& v, bool fallback)
{
    return v.isBool() ? v.toBool() : fallback;
}

int readInt(const QJsonValue& v, int fallback)
{
    if (v.isDouble()) {
        return static_cast<int>(v.toDouble());
    }
    if (v.isString()) {
        bool ok = false;
        const int n = v.toString().toInt(&ok);
        return ok ? n : fallback;
    }
    return fallback;
}

double readDouble(const QJsonValue& v, double fallback)
{
    if (v.isDouble()) {
        return v.toDouble();
    }
    if (v.isString()) {
        bool ok = false;
        const double n = v.toString().toDouble(&ok);
        return ok ? n : fallback;
    }
    return fallback;
}

QJsonObject readObject(const QJsonValue& v)
{
    // A server that sends [] where an object belongs gets an empty object,
    // not a decode failure. Nextcloud Social is careful here; its forks are not.
    return v.isObject() ? v.toObject() : QJsonObject{};
}

QJsonArray readArray(const QJsonValue& v)
{
    return v.isArray() ? v.toArray() : QJsonArray{};
}

}  // namespace aloha::models
