// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Account.h"

#include "aloha/models/SafeText.h"

namespace aloha::models {

Decoded<CustomEmoji> CustomEmoji::fromJson(const QJsonObject& o)
{
    CustomEmoji e;
    e.shortcode = readString(o[u"shortcode"]);
    if (e.shortcode.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/shortcode"),
                                           QStringLiteral("missing or empty")});
    }
    e.url = readMediaUrl(o[u"url"]).value_or(QUrl{});
    // 14 §4 item 5: a server that serves no distinct static_url leaves a
    // Reduce Motion reader with an animated emoji. Fall back to url so the
    // emoji at least renders.
    e.staticUrl = readMediaUrl(o[u"static_url"]).value_or(e.url);
    e.visibleInPicker = readBool(o[u"visible_in_picker"], true);
    e.category = readString(o[u"category"]);
    return e;
}

Decoded<AccountField> AccountField::fromJson(const QJsonObject& o)
{
    AccountField f;
    f.name  = readString(o[u"name"]);
    f.value = readString(o[u"value"]);
    f.verifiedAt = readDateTime(o[u"verified_at"]);
    return f;
}

QString Account::handleWithHost(const QString& localHost) const
{
    return isRemote() ? acct : acct + u'@' + localHost;
}

QString Account::host(const QString& localHost) const
{
    const qsizetype at = acct.indexOf(u'@');
    return at < 0 ? localHost : acct.mid(at + 1);
}

QString Account::bestName() const
{
    return displayName.isEmpty() ? username : displayName;
}

Decoded<Account> Account::fromJson(const QJsonObject& o)
{
    Account a;
    a.id = readId(o[u"id"]);
    if (a.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    a.username    = withoutBidiControls(readString(o[u"username"]), BidiScope::All);
    a.acct        = withoutBidiControls(readString(o[u"acct"], a.username), BidiScope::All);
    a.displayName = safeName(readString(o[u"display_name"]));
    a.note        = readString(o[u"note"]);
    a.url         = readUrl(o[u"url"]).value_or(QUrl{});

    a.avatar       = readMediaUrl(o[u"avatar"]);
    a.avatarStatic = readMediaUrl(o[u"avatar_static"]).or_else([&] { return a.avatar; });
    a.header       = readMediaUrl(o[u"header"]);
    a.headerStatic = readMediaUrl(o[u"header_static"]).or_else([&] { return a.header; });

    a.locked       = readBool(o[u"locked"]);
    a.bot          = readBool(o[u"bot"]);
    {
        const QJsonValue permissions = o[u"role"].toObject().value(u"permissions");
        a.rolePermissions = permissions.isString() ? permissions.toString().toLongLong()
                                                   : static_cast<qint64>(permissions.toDouble());
    }
    a.discoverable = readBool(o[u"discoverable"]);
    a.group        = readBool(o[u"group"]);
    a.suspended    = readBool(o[u"suspended"]);
    a.limited      = readBool(o[u"limited"]);

    a.createdAt    = readDateTime(o[u"created_at"]);
    a.lastStatusAt = readDateTime(o[u"last_status_at"]);

    a.followersCount = readInt(o[u"followers_count"]);
    a.followingCount = readInt(o[u"following_count"]);
    a.statusesCount  = readInt(o[u"statuses_count"]);

    a.fields = lossyArray<AccountField>(readArray(o[u"fields"]));
    a.emojis = lossyArray<CustomEmoji>(readArray(o[u"emojis"]));
    return a;
}

QJsonObject Account::toJson() const
{
    QJsonObject o;
    o[u"_v"]            = 1;
    o[u"id"]            = id;
    o[u"username"]      = username;
    o[u"acct"]          = acct;
    o[u"display_name"]  = displayName;
    o[u"note"]          = note;
    o[u"url"]           = url.toString();
    o[u"avatar"]        = avatar ? avatar->toString() : QString{};
    o[u"header"]        = header ? header->toString() : QString{};
    o[u"locked"]        = locked;
    o[u"bot"]           = bot;
    o[u"followers_count"] = followersCount;
    o[u"following_count"] = followingCount;
    o[u"statuses_count"]  = statusesCount;
    if (createdAt) {
        o[u"created_at"] = createdAt->toString(Qt::ISODateWithMs);
    }
    QJsonArray f;
    for (const AccountField& field : fields) {
        QJsonObject fo;
        fo[u"name"]  = field.name;
        fo[u"value"] = field.value;
        if (field.verifiedAt) {
            fo[u"verified_at"] = field.verifiedAt->toString(Qt::ISODateWithMs);
        }
        f.append(fo);
    }
    o[u"fields"] = f;
    QJsonArray e;
    for (const CustomEmoji& emoji : emojis) {
        QJsonObject eo;
        eo[u"shortcode"]  = emoji.shortcode;
        eo[u"url"]        = emoji.url.toString();
        eo[u"static_url"] = emoji.staticUrl.toString();
        e.append(eo);
    }
    o[u"emojis"] = e;
    return o;
}

}  // namespace aloha::models
