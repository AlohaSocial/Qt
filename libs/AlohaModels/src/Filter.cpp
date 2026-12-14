// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Filter.h"

#include <QRegularExpression>

namespace aloha::models {

bool FilterV2::isExpired(const QDateTime& now) const
{
    return expiresAt.has_value() && *expiresAt <= now;
}

bool FilterV2::appliesIn(FilterContext c) const
{
    return contexts.contains(c);
}

bool FilterV2::matches(const QString& plainText) const
{
    if (plainText.isEmpty()) {
        return false;
    }
    for (const FilterKeyword& k : keywords) {
        if (k.keyword.isEmpty()) {
            continue;
        }
        if (k.wholeWord) {
            static const QString pattern = QStringLiteral("\\b%1\\b");
            const QRegularExpression re(
                pattern.arg(QRegularExpression::escape(k.keyword)),
                QRegularExpression::CaseInsensitiveOption);
            if (re.match(plainText).hasMatch()) {
                return true;
            }
        } else if (plainText.contains(k.keyword, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

Decoded<FilterV2> FilterV2::fromJson(const QJsonObject& o)
{
    FilterV2 f;
    f.id = readId(o[u"id"]);
    if (f.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    f.title     = readString(o[u"title"]);
    f.actionRaw = readString(o[u"filter_action"], QStringLiteral("warn"));
    f.action    = filterActionFromString(f.actionRaw);
    f.expiresAt = readDateTime(o[u"expires_at"]);
    for (const QJsonValue& v : readArray(o[u"context"])) {
        const QString raw = v.toString();
        f.contextsRaw.push_back(raw);
        f.contexts.push_back(filterContextFromString(raw));
    }
    for (const QJsonValue& v : readArray(o[u"keywords"])) {
        const QJsonObject k = readObject(v);
        FilterKeyword kw;
        kw.id        = readId(k[u"id"]);
        kw.keyword   = readString(k[u"keyword"]);
        kw.wholeWord = readBool(k[u"whole_word"]);
        if (!kw.keyword.isEmpty()) {
            f.keywords.push_back(kw);
        }
    }
    for (const QJsonValue& v : readArray(o[u"statuses"])) {
        const QString statusId = v.toObject().value(u"status_id").toString();
        if (!statusId.isEmpty()) {
            f.statusIds.append(statusId);
        }
    }
    return f;
}

QJsonObject FilterV2::toJson() const
{
    QJsonObject o;
    o[u"_v"]            = 1;
    o[u"id"]            = id;
    o[u"title"]         = title;
    o[u"filter_action"] = actionRaw;
    if (expiresAt) { o[u"expires_at"] = expiresAt->toString(Qt::ISODateWithMs); }
    o[u"context"] = QJsonArray::fromStringList(contextsRaw);
    QJsonArray kws;
    for (const FilterKeyword& k : keywords) {
        QJsonObject ko;
        ko[u"id"]         = k.id;
        ko[u"keyword"]    = k.keyword;
        ko[u"whole_word"] = k.wholeWord;
        kws.append(ko);
    }
    o[u"keywords"] = kws;
    return o;
}

}  // namespace aloha::models
