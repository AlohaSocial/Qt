// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/testing/MockServer.h"

#include <QBuffer>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimeZone>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>

namespace aloha::network::testing {
namespace {

// The Social server's HideCountsMiddleware redacts these fields recursively
// for a reader who has hidden numbers, including a boost's nested status.
QJsonValue stripStatusCounts(QJsonValue value)
{
    if (value.isArray()) {
        QJsonArray rows;
        for (const QJsonValue& row : value.toArray()) rows.append(stripStatusCounts(row));
        return rows;
    }
    if (!value.isObject()) return value;
    QJsonObject object = value.toObject();
    if (object.contains(u"favourites_count") && object.contains(u"reblogs_count")) {
        for (const auto* key : {"favourites_count", "reblogs_count", "replies_count", "dislikes_count", "quotes_count"}) {
            const QString name = QString::fromLatin1(key);
            if (object.contains(name) && !object.value(name).isNull()) object[name] = 0;
        }
    }
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isArray() || it.value().isObject()) it.value() = stripStatusCounts(it.value());
    }
    return object;
}

/// A QNetworkReply that yields a canned payload on the next event-loop turn,
/// so callers see the same asynchrony a real reply has.
class MockReply : public QNetworkReply {
public:
    MockReply(QNetworkAccessManager::Operation op, const QNetworkRequest& request,
              int status, QByteArray body, const QByteArray& link,
              const QByteArray& contentType, QObject* parent, bool silent = false)
        : QNetworkReply(parent), body_(std::move(body))
    {
        setRequest(request);
        setUrl(request.url());
        setOperation(op);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        setHeader(QNetworkRequest::ContentTypeHeader, contentType);
        if (!link.isEmpty()) {
            setRawHeader("Link", link);
        }
        if (status == 429) {
            setRawHeader("Retry-After", "1");
        }
        if (status >= 400) {
            setError(status == 404 ? ContentNotFoundError : UnknownContentError,
                     QStringLiteral("mock %1").arg(status));
        } else if (status == 0) {
            setError(HostNotFoundError, QStringLiteral("mock: no network"));
        }
        open(ReadOnly | Unbuffered);
        if (!silent) {
            QTimer::singleShot(0, this, &MockReply::answer);
        }
    }

    void answer()
    {
        if (isFinished()) {
            return;
        }
        setFinished(true);
        if (!body_.isEmpty()) {
            Q_EMIT readyRead();
        }
        Q_EMIT finished();
    }

    void abort() override
    {
        if (!isFinished()) {
            setError(OperationCanceledError, QStringLiteral("aborted"));
            body_.clear();
            answer();
        }
    }
    void setETag(const QByteArray& etag) { setRawHeader("ETag", etag); }
    [[nodiscard]] qint64 bytesAvailable() const override
    {
        return body_.size() - offset_ + QIODevice::bytesAvailable();
    }
    [[nodiscard]] bool isSequential() const override { return true; }

protected:
    qint64 readData(char* data, qint64 maxSize) override
    {
        if (offset_ >= body_.size()) {
            return -1;
        }
        const qint64 n = std::min<qint64>(maxSize, body_.size() - offset_);
        std::memcpy(data, body_.constData() + offset_, static_cast<size_t>(n));
        offset_ += n;
        return n;
    }

private:
    QByteArray body_;
    qint64 offset_ = 0;
};

QByteArray toJson(const QJsonObject& o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray toJson(const QJsonArray& a)
{
    return QJsonDocument(a).toJson(QJsonDocument::Compact);
}

QJsonObject account(const QString& id, const QString& username,
                    const QString& acct, bool emptyAvatar = false)
{
    QJsonObject a;
    a[u"id"] = id;
    a[u"username"] = username;
    a[u"acct"] = acct;
    a[u"display_name"] = username;
    // 04 §2 rule 2 — Nextcloud Social can send "" here.
    a[u"avatar"] = emptyAvatar ? QStringLiteral("")
                               : QStringLiteral("https://cloud.example/a.png");
    a[u"url"] = QStringLiteral("https://cloud.example/@%1").arg(username);
    a[u"followers_count"] = 10;
    a[u"following_count"] = 5;
    a[u"statuses_count"] = 42;
    return a;
}

QJsonObject status(int n, bool numericIds, bool video)
{
    QJsonObject s;
    if (numericIds) {
        s[u"id"] = n;   // Nextcloud Social sends numeric nids
    } else {
        s[u"id"] = QString::number(1000000000000000000LL + n);   // snowflake
    }
    s[u"uri"] = QStringLiteral("https://cloud.example/s/%1").arg(n);
    s[u"url"] = QStringLiteral("https://cloud.example/@alice/%1").arg(n);
    s[u"created_at"] =
        QDateTime::currentDateTimeUtc().addSecs(-n * 60).toString(Qt::ISODateWithMs);
    s[u"content"] = QStringLiteral("<p>Status number %1</p>").arg(n);
    s[u"visibility"] = QStringLiteral("public");
    s[u"replies_count"] = n % 5;
    s[u"reblogs_count"] = n % 7;
    s[u"favourites_count"] = n % 11;
    s[u"account"] = account(QStringLiteral("1"), QStringLiteral("alice"),
                            QStringLiteral("alice"), numericIds);
    if (video) {
        QJsonObject meta;
        QJsonObject original;
        original[u"width"] = 720;
        original[u"height"] = 1280;
        original[u"duration"] = 24;
        meta[u"original"] = original;
        QJsonObject att;
        att[u"id"] = QStringLiteral("m%1").arg(n);
        att[u"type"] = QStringLiteral("video");
        att[u"url"] = QStringLiteral("https://cloud.example/media/%1.mp4").arg(n);
        att[u"meta"] = meta;
        s[u"media_attachments"] = QJsonArray{att};
    }
    return s;
}

}  // namespace

MockServer::MockServer(Flavour flavour, QObject* parent)
    : QNetworkAccessManager(parent), flavour_(flavour)
{
}

QUrl MockServer::expectedApiBase() const
{
    if (flavour_ == Flavour::NextcloudNoRewrite) {
        return QUrl(QStringLiteral("https://%1/index.php/apps/social/").arg(host_));
    }
    return QUrl(QStringLiteral("https://%1/").arg(host_));
}

bool MockServer::pathIsUnderApiBase(QString& path) const
{
    if (flavour_ == Flavour::NextcloudNoRewrite) {
        // The whole point of this configuration: nothing answers at the root.
        const QString prefix = QStringLiteral("/index.php/apps/social/");
        if (!path.startsWith(prefix)) {
            return false;
        }
        path = u'/' + path.sliced(prefix.size());
        return true;
    }
    return true;
}

QByteArray MockServer::timelinePage(const QUrlQuery& query, int idOffset) const
{
    const bool numericIds = flavour_ != Flavour::Mastodon43;
    const bool onlyVideo =
        query.queryItemValue(QStringLiteral("only_video")) == QLatin1String("true")
        || query.queryItemValue(QStringLiteral("only_short")) == QLatin1String("true");
    const int limit = query.hasQueryItem(QStringLiteral("limit"))
                          ? query.queryItemValue(QStringLiteral("limit")).toInt()
                          : 20;
    const int count = std::min(limit, pageSize_);

    QJsonArray page;
    for (int i = 0; i < count; ++i) {
        QJsonObject s = status(idOffset + i + 1, numericIds, onlyVideo);
        if (flavour_ == Flavour::MalformedEntities && i == 1) {
            // 04 §2 rule 1 — one bad element must not take the page down.
            s.remove(QStringLiteral("id"));
        }
        page.append(s);
    }
    return QJsonDocument(page).toJson(QJsonDocument::Compact);
}

std::optional<MockServer::Route> MockServer::wellbeingRoute(QString path,
                                                           const QByteArray& method,
                                                           const QByteArray& body)
{
    const bool preferences = path.endsWith(QLatin1String("/api/v1/preferences"));
    const bool route = path.endsWith(QLatin1String("/api/v1/social/break_reminder"));
    if (!preferences && !route) {
        return std::nullopt;
    }
    if (!pathIsUnderApiBase(path)) {
        return Route{404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    const bool aloha = flavour_ == Flavour::NextcloudRewritten
                    || flavour_ == Flavour::NextcloudNoRewrite
                    || flavour_ == Flavour::MalformedEntities;

    if (preferences && method == "GET") {
        QJsonObject prefs;
        prefs[u"posting:default:visibility"] = QStringLiteral("public");
        prefs[u"posting:default:sensitive"] = false;
        prefs[u"posting:default:language"] = QJsonValue::Null;
        prefs[u"reading:expand:media"] = QStringLiteral("default");
        prefs[u"reading:expand:spoilers"] = false;
        // The per-user key exists only on Aloha Social; a Mastodon document
        // simply does not have it.
        if (aloha) {
            prefs[u"wellbeing:break_reminder_minutes"] = breakReminderMinutes_;
        }
        return Route{200, toJson(prefs)};
    }
    if (!route || !aloha) {
        return Route{404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    if (method == "PATCH") {
        if (refuseBreakReminderWrites_) {
            return Route{500, QByteArrayLiteral(R"({"error":"Internal Server Error"})")};
        }
        const QJsonValue minutes = QJsonDocument::fromJson(body).object().value(u"minutes");
        const int value = minutes.toInt(-1);
        if (!minutes.isDouble() || value < 0 || value > 1440) {
            return Route{422, QByteArrayLiteral(R"({"error":"minutes must be 0 to 1440"})")};
        }
        breakReminderMinutes_ = value;
    } else if (method != "GET") {
        return Route{405, QByteArrayLiteral(R"({"error":"Method Not Allowed"})")};
    }
    return Route{200, toJson(QJsonObject{{QStringLiteral("minutes"), breakReminderMinutes_}})};
}

// ---- Batch 5: accounts and profiles ---------------------------------------

namespace {

/// The parts of a multipart/form-data body, by name; a file part's filename
/// and type under "<name>@filename" and "<name>@type". The boundary is read
/// from the body's first line, as a server reading the stream would.
QHash<QString, QByteArray> parseMultipart(const QByteArray& body)
{
    QHash<QString, QByteArray> parts;
    const qsizetype eol = body.indexOf("\r\n");
    if (!body.startsWith("--") || eol < 0) {
        return parts;
    }
    const QByteArray delimiter = "\r\n" + body.first(eol);
    qsizetype pos = eol + 2;
    while (pos < body.size()) {
        const qsizetype headersEnd = body.indexOf("\r\n\r\n", pos);
        if (headersEnd < 0) {
            break;
        }
        const QByteArray headers = body.mid(pos, headersEnd - pos);
        const qsizetype next = body.indexOf(delimiter, headersEnd + 4);
        if (next < 0) {
            break;
        }
        const QByteArray value = body.mid(headersEnd + 4, next - headersEnd - 4);
        static const QRegularExpression nameRe(QStringLiteral("name=\"([^\"]*)\""));
        static const QRegularExpression fileRe(QStringLiteral("filename=\"([^\"]*)\""));
        static const QRegularExpression typeRe(QStringLiteral("Content-Type: ([^\r\n]+)"));
        const QString text = QString::fromUtf8(headers);
        const QString name = nameRe.match(text).captured(1);
        parts.insert(name, value);
        if (const auto file = fileRe.match(text); file.hasMatch()) {
            parts.insert(name + QStringLiteral("@filename"), file.captured(1).toUtf8());
        }
        if (const auto type = typeRe.match(text); type.hasMatch()) {
            parts.insert(name + QStringLiteral("@type"), type.captured(1).toUtf8());
        }
        pos = next + delimiter.size();
        if (body.mid(pos, 2) == "--") {
            break;
        }
        pos += 2;   // the line break after the delimiter
    }
    return parts;
}

}  // namespace

void MockServer::setAnswer(const QByteArray& method, const QString& path, const QJsonValue& body,
                           Access access, int status)
{
    given_.insert(method + ' ' + path.toUtf8(),
                  {status, body.isArray() ? toJson(body.toArray()) : toJson(body.toObject()), access});
}

void MockServer::setProfileField(const QString& name, const QJsonValue& value)
{
    static_cast<void>(profile());   // filled in on first use
    profile_.insert(name, value);
}

QJsonObject MockServer::profile() const
{
    if (profile_.isEmpty()) {
        profile_ = account(QStringLiteral("1"), QStringLiteral("alice"), QStringLiteral("alice"));
        profile_[u"display_name"] = QStringLiteral("Alice");
        profile_[u"note"] = QStringLiteral("<p>Hello from Alice</p>");
        profile_[u"header"] = QStringLiteral("https://cloud.example/h.png");
        profile_[u"locked"] = false;
        profile_[u"bot"] = false;
        profile_[u"discoverable"] = true;
        profile_[u"indexable"] = false;
        profile_[u"created_at"] = QStringLiteral("2024-03-01T00:00:00.000Z");
        profile_[u"fields"] = QJsonArray{QJsonObject{
            {QStringLiteral("name"), QStringLiteral("Site")},
            {QStringLiteral("value"),
             QStringLiteral("<a href=\"https://alice.example\">alice.example</a>")},
            {QStringLiteral("verified_at"), QStringLiteral("2025-01-01T00:00:00.000Z")}}};
        profile_[u"source"] = QJsonObject{
            {QStringLiteral("note"), QStringLiteral("Hello from Alice")},
            {QStringLiteral("fields"),
             QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("Site")},
                                    {QStringLiteral("value"),
                                     QStringLiteral("https://alice.example")}}}},
            {QStringLiteral("privacy"), QStringLiteral("public")},
            {QStringLiteral("sensitive"), false},
            {QStringLiteral("language"), QString()}};
    }
    return profile_;
}

QJsonObject& MockServer::relationshipEntry(const QString& id)
{
    auto it = relationships_.find(id);
    if (it == relationships_.end()) {
        QJsonObject r;
        r[u"id"] = id;
        for (const char* key : {"following", "followed_by", "requested", "blocking",
                                "muting", "muting_notifications", "domain_blocking",
                                "endorsed", "notifying"}) {
            r[QString::fromLatin1(key)] = false;
        }
        r[u"showing_reblogs"] = true;
        r[u"note"] = QString();
        it = relationships_.insert(id, r);
    }
    return *it;
}

QJsonObject MockServer::relationship(const QString& id) const
{
    return relationships_.value(id);
}

void MockServer::setRelationship(const QString& id, const QJsonObject& fields)
{
    QJsonObject& r = relationshipEntry(id);
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        r.insert(it.key(), it.value());
    }
}

std::optional<MockServer::Route> MockServer::accountsRoute(QString path, const QUrlQuery& query,
                                                           const QByteArray& method,
                                                           const QByteArray& body)
{
    const bool relevant = path.contains(QLatin1String("/api/v1/accounts/"))
                       || path.contains(QLatin1String("/api/v1.1/accounts/"))
                       || path.endsWith(QLatin1String("/api/v1/endorsements"))
                       || path.contains(QLatin1String("/api/v1/profile/"));
    if (!relevant || !pathIsUnderApiBase(path)) {
        return std::nullopt;
    }
    const auto notFound = Route{404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    const bool get = method == "GET";
    const bool post = method == "POST";
    const QUrlQuery form(QString::fromUtf8(body));

    // ---- The reader's own account ----------------------------------------
    if (path == QLatin1String("/api/v1/accounts/verify_credentials") && get) {
        if (caller_.first != QLatin1String("1")) {
            return Route{200, toJson(account(caller_.first, caller_.second, caller_.second))};
        }
        QJsonObject me = profile();
        if (flavour_ != Flavour::Mastodon43 && !profile_.contains(u"avatar_set")) {
            // 04 §2 rule 2 — Nextcloud Social can send "" for the avatar.
            me[u"avatar"] = QStringLiteral("");
        }
        return Route{200, toJson(me)};
    }
    if (path == QLatin1String("/api/v1/accounts/update_credentials") && method == "PATCH") {
        lastProfileUpdate_ = parseMultipart(body);
        const auto& parts = lastProfileUpdate_;
        if (managedIdentity_
            && (parts.contains(QStringLiteral("display_name"))
                || parts.contains(QStringLiteral("avatar"))
                || parts.contains(QStringLiteral("header")))) {
            return Route{422, QByteArrayLiteral(
                                  R"({"error":"Validation failed: managed by the server"})")};
        }
        QJsonObject me = profile();
        QJsonObject source = me.value(u"source").toObject();
        const auto text = [&parts](const char* key) {
            return QString::fromUtf8(parts.value(QString::fromLatin1(key)));
        };
        if (parts.contains(QStringLiteral("display_name"))) {
            me[u"display_name"] = text("display_name");
        }
        if (parts.contains(QStringLiteral("note"))) {
            source[u"note"] = text("note");
            me[u"note"] = QStringLiteral("<p>%1</p>").arg(text("note").toHtmlEscaped());
        }
        if (parts.contains(QStringLiteral("avatar"))) {
            me[u"avatar"] = QStringLiteral("https://cloud.example/new-avatar.png");
            me[u"avatar_set"] = true;
        }
        if (parts.contains(QStringLiteral("header"))) {
            me[u"header"] = QStringLiteral("https://cloud.example/new-header.png");
        }
        if (parts.contains(QStringLiteral("fields_attributes[0][name]"))) {
            QJsonArray plain;
            QJsonArray shown;
            for (int i = 0; parts.contains(QStringLiteral("fields_attributes[%1][name]").arg(i));
                 ++i) {
                const QString name = QString::fromUtf8(
                    parts.value(QStringLiteral("fields_attributes[%1][name]").arg(i)));
                const QString value = QString::fromUtf8(
                    parts.value(QStringLiteral("fields_attributes[%1][value]").arg(i)));
                if (name.isEmpty() && value.isEmpty()) {
                    continue;   // an empty row drops the field
                }
                plain.append(QJsonObject{{QStringLiteral("name"), name},
                                         {QStringLiteral("value"), value}});
                shown.append(QJsonObject{{QStringLiteral("name"), name},
                                         {QStringLiteral("value"), value.toHtmlEscaped()}});
            }
            source[u"fields"] = plain;
            me[u"fields"] = shown;
        }
        for (const char* key : {"locked", "discoverable", "indexable", "bot"}) {
            const QString k = QString::fromLatin1(key);
            if (parts.contains(k)) {
                me[k] = parts.value(k) == "true";
            }
        }
        if (parts.contains(QStringLiteral("source[privacy]"))) {
            source[u"privacy"] = text("source[privacy]");
        }
        if (parts.contains(QStringLiteral("source[sensitive]"))) {
            source[u"sensitive"] = parts.value(QStringLiteral("source[sensitive]")) == "true";
        }
        me[u"source"] = source;
        profile_ = me;
        return Route{200, toJson(me)};
    }
    if ((path == QLatin1String("/api/v1/profile/avatar")
         || path == QLatin1String("/api/v1/profile/header"))
        && method == "DELETE") {
        if (managedIdentity_) {
            return Route{422, QByteArrayLiteral(R"({"error":"managed by the server"})")};
        }
        QJsonObject me = profile();
        me[path.endsWith(QLatin1String("avatar")) ? u"avatar" : u"header"] = QString();
        profile_ = me;
        return Route{200, toJson(me)};
    }
    if (path == QLatin1String("/api/v1/endorsements") && get) {
        QJsonArray people;
        for (const auto& [id, rel] : relationships_.asKeyValueRange()) {
            if (rel.value(u"endorsed").toBool()) {
                people.append(account(id, QStringLiteral("person%1").arg(id),
                                      QStringLiteral("person%1@other.example").arg(id)));
            }
        }
        return Route{200, toJson(people)};
    }

    // ---- Relationships -----------------------------------------------------
    if (path == QLatin1String("/api/v1/accounts/relationships") && get) {
        QJsonArray out;
        for (const QString& id : query.allQueryItemValues(QStringLiteral("id[]"))) {
            out.append(relationshipEntry(id));
        }
        return Route{200, toJson(out)};
    }
    if (path == QLatin1String("/api/v1/accounts/familiar_followers") && get) {
        static const QStringList names{QStringLiteral("bob"), QStringLiteral("carol"),
                                       QStringLiteral("dan"), QStringLiteral("erin"),
                                       QStringLiteral("frank")};
        QJsonArray out;
        for (const QString& id : query.allQueryItemValues(QStringLiteral("id[]"))) {
            QJsonArray people;
            for (int i = 0; i < familiarFollowers_; ++i) {
                const QString name = names.value(i % names.size());
                people.append(account(QString::number(2 + i), name,
                                      name + QStringLiteral("@other.example")));
            }
            out.append(QJsonObject{{QStringLiteral("id"), id},
                                   {QStringLiteral("accounts"), people}});
        }
        return Route{200, toJson(out)};
    }

    const QString id = path.section(u'/', 4, 4);
    const QString action = path.section(u'/', 5, 5);
    if (path.endsWith(QLatin1String("/lists")) && get) {
        // G76 — the reader's lists this account is on: the first, for 7.
        QJsonArray on;
        for (const QJsonValue& l : lists_) {
            if (listMembers_.value(l.toObject().value(u"id").toString()).contains(id)) {
                on.append(l);
            }
        }
        return Route{200, toJson(on)};
    }
    if (path == QLatin1String("/api/v1/accounts/search") && get) {
        QJsonArray list;
        list.append(account(QStringLiteral("7"), QStringLiteral("alice"), QStringLiteral("alice")));
        return Route{200, toJson(list)};
    }
    if (path.startsWith(QLatin1String("/api/v1/accounts/")) && post && !action.isEmpty()) {
        if (failStatusActions_) {
            return Route{500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
        }
        QJsonObject& r = relationshipEntry(id);
        if (action == QLatin1String("follow")) {
            if (lockedAccounts_.contains(id) && !r.value(u"following").toBool()) {
                r[u"requested"] = true;
            } else {
                r[u"following"] = true;
            }
            if (form.hasQueryItem(QStringLiteral("reblogs"))) {
                r[u"showing_reblogs"] =
                    form.queryItemValue(QStringLiteral("reblogs")) == QLatin1String("true");
            }
            if (form.hasQueryItem(QStringLiteral("notify"))) {
                r[u"notifying"] =
                    form.queryItemValue(QStringLiteral("notify")) == QLatin1String("true");
            }
        } else if (action == QLatin1String("unfollow")) {
            r[u"following"] = false;
            r[u"requested"] = false;
            r[u"notifying"] = false;
        } else if (action == QLatin1String("block")) {
            r[u"blocking"] = true;
            r[u"following"] = false;
            r[u"followed_by"] = false;
        } else if (action == QLatin1String("unblock")) {
            r[u"blocking"] = false;
        } else if (action == QLatin1String("mute")) {
            r[u"muting"] = true;
            r[u"muting_notifications"] =
                form.queryItemValue(QStringLiteral("notifications")) != QLatin1String("false");
        } else if (action == QLatin1String("unmute")) {
            r[u"muting"] = false;
            r[u"muting_notifications"] = false;
        } else if (action == QLatin1String("note")) {
            r[u"note"] = form.queryItemValue(QStringLiteral("comment"), QUrl::FullyDecoded);
        } else if (action == QLatin1String("pin")) {
            r[u"endorsed"] = true;
        } else if (action == QLatin1String("unpin")) {
            r[u"endorsed"] = false;
        } else if (action == QLatin1String("remove_from_followers")) {
            r[u"followed_by"] = false;
        } else {
            return notFound;
        }
        return Route{200, toJson(r)};
    }

    // ---- What a profile shows ---------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1.1/accounts/")) && action == QLatin1String("tagged")
        && get) {
        return Route{200, timelinePage(query, 600)};
    }
    if (path.startsWith(QLatin1String("/api/v1/accounts/")) && get) {
        if (action == QLatin1String("statuses")) {
            if (query.queryItemValue(QStringLiteral("pinned")) == QLatin1String("true")) {
                QJsonArray pinned;
                const bool numericIds = flavour_ != Flavour::Mastodon43;
                for (int n : {450, 451}) {
                    QJsonObject s = status(n, numericIds, false);
                    s[u"pinned"] = true;
                    pinned.append(s);
                }
                return Route{200, toJson(pinned)};
            }
            return Route{200, timelinePage(query, 400)};
        }
        if (action == QLatin1String("featured_tags")) {
            QJsonArray tags;
            int n = 0;
            for (const QString& tag : std::as_const(featuredTags_)) {
                tags.append(QJsonObject{
                    {QStringLiteral("id"), QString::number(++n)},
                    {QStringLiteral("name"), tag},
                    {QStringLiteral("url"),
                     QStringLiteral("https://cloud.example/tags/%1").arg(tag)},
                    {QStringLiteral("statuses_count"), 3}});
            }
            return Route{200, toJson(tags)};
        }
        if (action.isEmpty() && !id.isEmpty()) {
            if (id == QLatin1String("1")) {
                return Route{200, toJson(profile())};
            }
            QJsonObject a = account(id, QStringLiteral("person%1").arg(id),
                                    QStringLiteral("person%1@other.example").arg(id));
            a[u"locked"] = lockedAccounts_.contains(id);
            if (id == movedAccount_) {
                a[u"moved"] = account(QStringLiteral("77"), QStringLiteral("newhome"),
                                      QStringLiteral("newhome@new.example"));
            }
            return Route{200, toJson(a)};
        }
    }
    return std::nullopt;
}

MockServer::Route MockServer::resolve(const QString& rawPath, const QUrlQuery& query,
                                      Operation op, const QByteArray& body) const
{
    QString path = rawPath;

    // Served at the true domain root whatever the rewrite situation — 03 §2.
    if (path.startsWith(QLatin1String("/.well-known/nodeinfo"))) {
        QJsonObject software;
        software[u"name"] = flavour_ == Flavour::Mastodon43
                                ? QStringLiteral("mastodon")
                                : QStringLiteral("nextcloud social");
        software[u"version"] = QStringLiteral("29.0.0");
        QJsonObject root;
        root[u"software"] = software;
        return {200, toJson(root), {}, "application/json"};
    }
    if (path.startsWith(QLatin1String("/.well-known/webfinger"))) {
        return {200, QByteArrayLiteral(R"({"subject":"acct:alice@cloud.example"})")};
    }
    if (path == QLatin1String("/api/v1/streaming/health")
        || path == QLatin1String("/health")) {
        // StreamingBroken advertises the URL and refuses the upgrade, which
        // is what a reverse proxy that does not forward Upgrade looks like.
        return flavour_ == Flavour::StreamingWorking
                   ? Route{200, QByteArrayLiteral("OK"), {}, "text/plain"}
                   : Route{502, QByteArrayLiteral("bad gateway"), {}, "text/plain"};
    }

    if (!pathIsUnderApiBase(path)) {
        return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }

    if (flavour_ == Flavour::RateLimited && ++requestCount_ > 2) {
        return {429, QByteArrayLiteral(R"({"error":"Too many requests"})")};
    }

    // ---- Instance ---------------------------------------------------------
    if (path == QLatin1String("/api/v2/instance")) {
        QJsonObject statuses;
        statuses[u"max_characters"] = flavour_ == Flavour::Mastodon43 ? 500 : 5000;
        statuses[u"max_media_attachments"] = flavour_ == Flavour::Mastodon43 ? 4 : 10;
        statuses[u"characters_reserved_per_url"] = 23;
        QJsonObject media;
        media[u"image_size_limit"] = 10485760;
        media[u"video_size_limit"] = 2147483648LL;
        media[u"supported_mime_types"] =
            QJsonArray{QStringLiteral("image/jpeg"), QStringLiteral("video/mp4")};
        QJsonObject config;
        config[u"statuses"] = statuses;
        config[u"media_attachments"] = media;
        config[u"translation"] = QJsonObject{
            {QStringLiteral("enabled"), flavour_ != Flavour::NoExtensions}};

        QJsonObject urls;
        const bool streaming = flavour_ == Flavour::StreamingWorking
                            || flavour_ == Flavour::StreamingBroken
                            || flavour_ == Flavour::Mastodon43;
        if (streaming) {
            urls[u"streaming"] = QStringLiteral("wss://%1").arg(host_);
        }
        config[u"urls"] = urls;
        if (!liveFeedsLocal_.isEmpty() || !liveFeedsRemote_.isEmpty()) {
            config[u"timelines_access"] = QJsonObject{
                {QStringLiteral("live_feeds"),
                 QJsonObject{{QStringLiteral("local"), liveFeedsLocal_},
                             {QStringLiteral("remote"), liveFeedsRemote_}}}};
        }

        QJsonObject root;
        root[u"domain"] = host_;
        root[u"title"] = QStringLiteral("Example");
        root[u"version"] = QStringLiteral("4.3.0");
        root[u"configuration"] = config;
        // 08 §1 — "" is the server saying "do not offer push".
        root[u"vapid_key"] = QStringLiteral("");
        root[u"registrations"] = QJsonObject{{QStringLiteral("enabled"), false}};
        return {200, toJson(root)};
    }
    if (path == QLatin1String("/api/v1/instance")) {
        QJsonObject root;
        root[u"uri"] = host_;
        root[u"title"] = QStringLiteral("Example");
        root[u"version"] = QStringLiteral("4.3.0");
        root[u"stats"] = QJsonArray{};   // a fork that sends [] where {} belongs
        root[u"urls"] = QJsonObject{};
        root[u"vapid_key"] = QStringLiteral("");
        return {200, toJson(root)};
    }
    if (path == QLatin1String("/api/v1/instance/rules")) {
        QJsonArray rules;
        rules.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("1")},
                                 {QStringLiteral("text"), QStringLiteral("Be kind")}});
        return {200, QJsonDocument(rules).toJson(QJsonDocument::Compact)};
    }

    // G94 — the admin API, for a moderator.
    if (path == QLatin1String("/api/v1/admin/reports")) {
        QJsonObject reporter{{QStringLiteral("id"), QStringLiteral("5")}, {QStringLiteral("username"), QStringLiteral("bob")},
                             {QStringLiteral("account"), account(QStringLiteral("5"), QStringLiteral("bob"), QStringLiteral("bob@cloud.example"))}};
        QJsonObject target{{QStringLiteral("id"), QStringLiteral("9")}, {QStringLiteral("username"), QStringLiteral("spammer")},
                           {QStringLiteral("account"), account(QStringLiteral("9"), QStringLiteral("spammer"), QStringLiteral("spammer@spam.example"))}};
        QJsonArray reports{QJsonObject{{QStringLiteral("id"), QStringLiteral("1")}, {QStringLiteral("category"), QStringLiteral("spam")},
                                       {QStringLiteral("comment"), QStringLiteral("Selling things in every reply.")},
                                       {QStringLiteral("action_taken"), false}, {QStringLiteral("account"), reporter},
                                       {QStringLiteral("target_account"), target}, {QStringLiteral("assigned_account"), QJsonValue()},
                                       {QStringLiteral("statuses"), QJsonArray{}}, {QStringLiteral("rules"), QJsonArray{}}}};
        return {200, QJsonDocument(reports).toJson(QJsonDocument::Compact)};
    }

    // The account backup into Files (social#3247).
    if (path == QLatin1String("/api/v1/social/backup")
        && (flavour_ == Flavour::NextcloudRewritten || flavour_ == Flavour::NextcloudNoRewrite)) {
        return {200, toJson(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("frequency"), QStringLiteral("weekly")},
                                        {QStringLiteral("folder"), QStringLiteral("Aloha Social/Backups")}, {QStringLiteral("keep"), 4},
                                        {QStringLiteral("last_backup_at"), QStringLiteral("2026-12-12T03:00:00Z")},
                                        {QStringLiteral("next_backup_at"), QStringLiteral("2026-12-19T03:00:00Z")},
                                        {QStringLiteral("last_error"), QJsonValue()}, {QStringLiteral("running"), false}})};
    }

    // G77 — collections.
    if (path == QLatin1String("/api/v1/collections")
        && (flavour_ == Flavour::NextcloudRewritten || flavour_ == Flavour::NextcloudNoRewrite)) {
        QJsonArray list;
        list.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("1")}, {QStringLiteral("title"), QStringLiteral("Summer 2026")},
                                {QStringLiteral("description"), QString()}, {QStringLiteral("visibility"), QStringLiteral("public")},
                                {QStringLiteral("size"), 12}, {QStringLiteral("posts"), QJsonArray{}}});
        list.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("2")}, {QStringLiteral("title"), QStringLiteral("Recipes")},
                                {QStringLiteral("description"), QString()}, {QStringLiteral("visibility"), QStringLiteral("followers")},
                                {QStringLiteral("size"), 1}, {QStringLiteral("posts"), QJsonArray{}}});
        return {200, QJsonDocument(list).toJson(QJsonDocument::Compact)};
    }

    // G85 — About this server.
    if (path == QLatin1String("/api/v1/instance/extended_description")) {
        return {200, toJson(QJsonObject{
                         {QStringLiteral("updated_at"), QStringLiteral("2026-11-01T10:00:00Z")},
                         {QStringLiteral("content"),
                          QStringLiteral("<p>A small server for friends and family.</p>")}})};
    }
    if (path == QLatin1String("/api/v1/instance/privacy_policy")) {
        return {200, toJson(QJsonObject{
                         {QStringLiteral("updated_at"), QStringLiteral("2026-10-01T10:00:00Z")},
                         {QStringLiteral("content"), QStringLiteral("<p>We keep what you post.</p>")}})};
    }
    if (path == QLatin1String("/api/v1/instance/terms_of_service")) {
        return {404, QByteArrayLiteral(R"({"error":"Record not found"})")};
    }
    if (path == QLatin1String("/api/v1/instance/peers")) {
        return {200, QJsonDocument(QJsonArray{QStringLiteral("mastodon.social"),
                                              QStringLiteral("pixelfed.social"),
                                              QStringLiteral("other.example")})
                         .toJson(QJsonDocument::Compact)};
    }
    if (path == QLatin1String("/api/v1/instance/activity")) {
        QJsonArray weeks;
        for (int w = 0; w < 4; ++w) {
            weeks.append(QJsonObject{{QStringLiteral("week"), QString::number(1765000000 - w * 604800)},
                                     {QStringLiteral("statuses"), QString::number(120 - w * 10)},
                                     {QStringLiteral("logins"), QString::number(30 - w)},
                                     {QStringLiteral("registrations"), QString::number(w)}});
        }
        return {200, QJsonDocument(weeks).toJson(QJsonDocument::Compact)};
    }
    if (path == QLatin1String("/api/v1/instance/domain_blocks")) {
        return {200, QJsonDocument(QJsonArray{QJsonObject{
                                       {QStringLiteral("domain"), QStringLiteral("spam.example")},
                                       {QStringLiteral("severity"), QStringLiteral("suspend")},
                                       {QStringLiteral("comment"), QStringLiteral("Spam")}}})
                         .toJson(QJsonDocument::Compact)};
    }

    // ---- Extension probes — 02 §3 ----------------------------------------
    const bool hasExtensions = flavour_ == Flavour::NextcloudRewritten
                            || flavour_ == Flavour::NextcloudNoRewrite
                            || flavour_ == Flavour::MalformedEntities;
    if (path == QLatin1String("/api/v2/config")) {
        return hasExtensions
            ? Route{200, QByteArrayLiteral(R"({"features":{"shorts":true},"limits":{"short_max_duration":180,"short_max_aspect_ratio":1}})")}
            : Route{404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    if (path == QLatin1String("/api/v1/stories/carousel") && hasExtensions && storyPeople_ > 0) {
        QJsonArray stories;
        const QDateTime now = QDateTime::currentDateTimeUtc();
        for (int p = 1; p <= storyPeople_; ++p) {
            for (int s = 1; s <= 2; ++s) {
                QJsonObject a = account(QString::number(p), QStringLiteral("friend%1").arg(p),
                                        QStringLiteral("friend%1@cloud.example").arg(p));
                stories.append(QJsonObject{
                    {QStringLiteral("id"), storyId(p, s)},
                    {QStringLiteral("account"), a},
                    {QStringLiteral("url"), QStringLiteral("https://cloud.example/stories/%1-%2.jpg").arg(p).arg(s)},
                    {QStringLiteral("type"), QStringLiteral("photo")},
                    {QStringLiteral("caption"), QStringLiteral("Morning at the beach")},
                    {QStringLiteral("duration"), 6},
                    {QStringLiteral("published_at"), now.addSecs(-3600).toString(Qt::ISODate)},
                    {QStringLiteral("expires_at"), now.addSecs(3600 * 20).toString(Qt::ISODate)},
                    {QStringLiteral("seen"), p > 2},
                    {QStringLiteral("view_count"), p == 1 ? 12 : -1}});
            }
        }
        return Route{200, toJson(stories)};
    }
    if (path == QLatin1String("/api/v1/videos/continue")
        || path == QLatin1String("/api/v1/stories/carousel")
        || path == QLatin1String("/api/v1/collections")) {
        return hasExtensions ? Route{200, QByteArrayLiteral("[]")}
                             : Route{404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }

    // ---- OAuth ------------------------------------------------------------
    if (path == QLatin1String("/api/v1/apps") && op == PostOperation) {
        QJsonObject app;
        app[u"id"] = QStringLiteral("1");
        app[u"client_id"] = QStringLiteral("mock-client-id");
        app[u"client_secret"] = QStringLiteral("mock-client-secret");
        app[u"redirect_uri"] = QStringLiteral("http://127.0.0.1:41337/oauth-callback");
        app[u"vapid_key"] = QStringLiteral("");
        return {200, toJson(app)};
    }
    if (path == QLatin1String("/oauth/token")) {
        QJsonObject token;
        token[u"access_token"] = QStringLiteral("mock-access-token");
        token[u"token_type"] = QStringLiteral("Bearer");
        token[u"scope"] = QStringLiteral("read write follow push");
        token[u"created_at"] = QDateTime::currentSecsSinceEpoch();
        return {200, toJson(token)};
    }
    if (path == QLatin1String("/api/v1/apps/verify_credentials")) {
        return {200, QByteArrayLiteral(R"({"name":"Aloha Social"})")};
    }
    if (path == QLatin1String("/api/v1/accounts/verify_credentials")) {
        return {200, toJson(account(QStringLiteral("1"), QStringLiteral("alice"),
                                    QStringLiteral("alice"),
                                    flavour_ != Flavour::Mastodon43))};
    }

    if (path == QLatin1String("/oauth/revoke") && op == PostOperation) {
        // RFC 7009 — 200 with an empty body, whether or not the token was
        // still valid.
        return {200, QByteArrayLiteral("{}")};
    }

    // G102 — Login Flow v2: the flow starts, and the first poll answers.
    if (path == QLatin1String("/index.php/login/v2") && op == PostOperation) {
        return {200, toJson(QJsonObject{
            {QStringLiteral("poll"), QJsonObject{{QStringLiteral("token"), QStringLiteral("poll-token")},
                                                 {QStringLiteral("endpoint"), QStringLiteral("https://cloud.example/login/v2/poll")}}},
            {QStringLiteral("login"), QStringLiteral("https://cloud.example/login/v2/flow/abc")}})};
    }
    if (path == QLatin1String("/login/v2/poll") && op == PostOperation) {
        return {200, toJson(QJsonObject{{QStringLiteral("server"), QStringLiteral("https://cloud.example")},
                                        {QStringLiteral("loginName"), QStringLiteral("alice")},
                                        {QStringLiteral("appPassword"), QStringLiteral("app-password")}})};
    }

    // G97–G99 — the Nextcloud Assistant (TaskProcessing): two task types,
    // a task scheduled as 42 that is done when asked.
    if (path == QLatin1String("/ocs/v2.php/taskprocessing/tasktypes") && op == GetOperation) {
        const QJsonObject types{
            {QStringLiteral("core:text2text:summary"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Summarize")}}},
            {QStringLiteral("core:text2text:changetone"),
             QJsonObject{{QStringLiteral("name"), QStringLiteral("Change tone")},
                         {QStringLiteral("inputShapeEnumValues"),
                          QJsonObject{{QStringLiteral("tone"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("Friendlier")},
                                                                                     {QStringLiteral("value"), QStringLiteral("friendly")}}}}}}}}};
        return {200, toJson(QJsonObject{{QStringLiteral("ocs"), QJsonObject{{QStringLiteral("data"), QJsonObject{{QStringLiteral("types"), types}}}}}})};
    }
    if (path == QLatin1String("/ocs/v2.php/taskprocessing/schedule") && op == PostOperation) {
        return {200, toJson(QJsonObject{{QStringLiteral("ocs"), QJsonObject{{QStringLiteral("data"), QJsonObject{
            {QStringLiteral("task"), QJsonObject{{QStringLiteral("id"), 42}, {QStringLiteral("status"), QStringLiteral("STATUS_SCHEDULED")}}}}}}}})};
    }
    if (path == QLatin1String("/ocs/v2.php/taskprocessing/task/42") && op == GetOperation) {
        return {200, toJson(QJsonObject{{QStringLiteral("ocs"), QJsonObject{{QStringLiteral("data"), QJsonObject{
            {QStringLiteral("task"), QJsonObject{{QStringLiteral("id"), 42}, {QStringLiteral("status"), QStringLiteral("STATUS_SUCCESSFUL")},
                                                 {QStringLiteral("output"), QJsonObject{{QStringLiteral("output"), QStringLiteral(" A short summary. ")}}}}}}}}}})};
    }

    if (auto safety = safetyRoute(path, query, op, body)) {
        return *safety;
    }

    // ---- Composer: scheduled posts, suggestions (Batch 6) ------------------
    if (path == QLatin1String("/api/v1/scheduled_statuses") && op == GetOperation) {
        QJsonArray list;
        list.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("s1")},
            {QStringLiteral("scheduled_at"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODate)},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("text"), QStringLiteral("Tomorrow's post")},
                                                   {QStringLiteral("visibility"), QStringLiteral("public")}}},
            {QStringLiteral("media_attachments"), QJsonArray{}}});
        return {200, toJson(list)};
    }
    if (path.startsWith(QLatin1String("/api/v1/scheduled_statuses/"))) {
        return {200, QByteArrayLiteral("{}")};
    }
    if (path == QLatin1String("/api/v1/custom_emojis") && op == GetOperation) {
        QJsonArray list;
        for (const char* code : {"blobcat", "blobfox", "party"}) {
            list.append(QJsonObject{{QStringLiteral("shortcode"), QString::fromLatin1(code)},
                                    {QStringLiteral("url"), QStringLiteral("https://cloud.example/e/%1.png").arg(QString::fromLatin1(code))},
                                    {QStringLiteral("static_url"), QStringLiteral("https://cloud.example/e/%1.png").arg(QString::fromLatin1(code))},
                                    {QStringLiteral("visible_in_picker"), true}});
        }
        return {200, toJson(list)};
    }

    // ---- Statuses, polls, search -----------------------------------------
    if (path == QLatin1String("/api/v1/statuses") && op == PostOperation) {
        return createStatus(body);
    }
    if (path.startsWith(QLatin1String("/api/v1/statuses/"))) {
        Route route = statusRoute(path, op, body);
        if (directMessages_ && route.status == 200) {
            // Every post in the answer becomes a direct one.
            QJsonDocument doc = QJsonDocument::fromJson(route.body);
            const auto direct = [](QJsonObject s) {
                s[u"visibility"] = QStringLiteral("direct");
                return s;
            };
            if (doc.isObject()) {
                QJsonObject o = doc.object();
                if (o.contains(u"ancestors")) {
                    for (const char* key : {"ancestors", "descendants"}) {
                        QJsonArray list;
                        for (const QJsonValue& v : o.value(QString::fromLatin1(key)).toArray()) {
                            list.append(direct(v.toObject()));
                        }
                        o[QString::fromLatin1(key)] = list;
                    }
                } else {
                    o = direct(o);
                }
                route.body = QJsonDocument(o).toJson(QJsonDocument::Compact);
            }
        }
        return route;
    }
    if (path.startsWith(QLatin1String("/api/v1/polls/")) && op == GetOperation
        && path.count(u'/') == 4) {
        // A refreshed poll: the count has moved since the timeline was read.
        QJsonObject poll;
        poll[u"id"] = path.section(u'/', 4, 4);
        poll[u"expired"] = false;
        poll[u"multiple"] = false;
        poll[u"votes_count"] = 5;
        poll[u"voters_count"] = 5;
        poll[u"voted"] = false;
        poll[u"options"] = QJsonArray{
            QJsonObject{{QStringLiteral("title"), QStringLiteral("Yes")},
                        {QStringLiteral("votes_count"), 4}},
            QJsonObject{{QStringLiteral("title"), QStringLiteral("No")},
                        {QStringLiteral("votes_count"), 1}}};
        return {200, toJson(poll)};
    }
    if (path.startsWith(QLatin1String("/api/v1/polls/"))
        && path.endsWith(QLatin1String("/votes")) && op == PostOperation) {
        const QString id = path.section(u'/', 4, 4);
        QJsonObject poll;
        poll[u"id"] = id;
        poll[u"expired"] = false;
        poll[u"multiple"] = false;
        poll[u"votes_count"] = 1;
        poll[u"voted"] = true;
        poll[u"own_votes"] = QJsonArray{0};
        poll[u"options"] = QJsonArray{
            QJsonObject{{QStringLiteral("title"), QStringLiteral("Yes")},
                        {QStringLiteral("votes_count"), 1}},
            QJsonObject{{QStringLiteral("title"), QStringLiteral("No")},
                        {QStringLiteral("votes_count"), 0}}};
        return {200, toJson(poll)};
    }
    if (path == QLatin1String("/api/v2/search")) {
        return searchResults(query);
    }
    if (path == QLatin1String("/api/v1/bookmarks")) {
        return {200, timelinePage(query, 200)};
    }
    if (path == QLatin1String("/api/v1/favourites")) {
        return {200, timelinePage(query, 300)};
    }
    if (path == QLatin1String("/api/v1/accounts/relationships")) {
        return {200, QByteArrayLiteral("[]")};
    }
    if (path.startsWith(QLatin1String("/api/v1/accounts/")) && op == PostOperation
        && (path.endsWith(QLatin1String("/block")) || path.endsWith(QLatin1String("/mute")))) {
        if (failStatusActions_) {
            return {500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
        }
        QJsonObject relationship;
        relationship[u"id"] = path.section(u'/', 4, 4);
        relationship[u"blocking"] = path.endsWith(QLatin1String("/block"));
        relationship[u"muting"] = path.endsWith(QLatin1String("/mute"));
        return {200, toJson(relationship)};
    }
    if (path.startsWith(QLatin1String("/api/v1/accounts/"))
        && path.endsWith(QLatin1String("/statuses"))) {
        return {200, timelinePage(query, 400)};
    }
    if (path.startsWith(QLatin1String("/api/v1/accounts/"))
        && path.count(u'/') == 4) {
        return {200, toJson(account(path.section(u'/', 4, 4), QStringLiteral("alice"),
                                    QStringLiteral("alice")))};
    }

    // ---- Markers, announcements. Batch 3. ---------------------------------
    if (path == QLatin1String("/api/v1/markers")) {
        return markersRoute(op, body);
    }
    if (path.startsWith(QLatin1String("/api/v1/announcements"))) {
        return announcementsRoute(path, op);
    }

    // DiscoveryController — people to follow, wrapped with where they are
    // from, and the directory, bare.
    const bool suggestions = path == QLatin1String("/api/v2/suggestions");
    if (suggestions || path == QLatin1String("/api/v1/directory")) {
        QJsonArray out;
        for (const int n : {31, 32}) {
            const QString name = QStringLiteral("person%1").arg(n);
            const QJsonObject person = account(QString::number(n), name,
                                               name + QStringLiteral("@other.example"));
            if (suggestions) {
                out.append(QJsonObject{{QStringLiteral("source"), QStringLiteral("global")},
                                       {QStringLiteral("account"), person}});
            } else {
                out.append(person);
            }
        }
        return {200, toJson(out)};
    }

    if (path == QLatin1String("/api/v1/conversations") && !conversations_.isEmpty()) {
        QJsonArray out;
        for (const int n : std::as_const(conversations_)) {
            const QString name = QStringLiteral("person%1").arg(n);
            out.append(QJsonObject{
                {QStringLiteral("id"), QString::number(n)},
                {QStringLiteral("unread"), unreadConversations_.contains(n)},
                {QStringLiteral("accounts"),
                 QJsonArray{account(QString::number(n), name,
                                    name + QStringLiteral("@other.example"))}},
                {QStringLiteral("last_status"), status(n, true, false)}});
        }
        return {200, toJson(out)};
    }

    // ---- Timelines --------------------------------------------------------
    if (!timeline_.isEmpty()
        && (path == QLatin1String("/api/v1/timelines/home")
            || path == QLatin1String("/api/v1/timelines/public")
            || path == QLatin1String("/api/v1/timelines/interests"))
        && !query.hasQueryItem(QStringLiteral("only_news"))
        && (hasExtensions || (!query.hasQueryItem(QStringLiteral("only_video"))
                              && !query.hasQueryItem(QStringLiteral("only_short"))))) {
        return worldPage(path, query);
    }
    if (path.startsWith(QLatin1String("/api/v1/timelines/"))) {
        // 02 §3 — only_video/only_news are Nextcloud Social's own; a server
        // without them answers 422 rather than silently ignoring the filter.
        const bool wantsExtensionFilter =
            query.hasQueryItem(QStringLiteral("only_video"))
            || query.hasQueryItem(QStringLiteral("only_short"))
            || query.hasQueryItem(QStringLiteral("only_news"));
        if (wantsExtensionFilter && !hasExtensions) {
            return {422, QByteArrayLiteral(R"({"error":"Unknown parameter"})")};
        }
        // Video pages are numbered apart from Home's, so the same row index
        // in Shorts and in Home is never the same post.
        const bool video = query.queryItemValue(QStringLiteral("only_video"))
                           == QLatin1String("true")
                        || query.queryItemValue(QStringLiteral("only_short")) == QLatin1String("true");
        const QByteArray page = timelinePage(query, video ? 500 : 0);
        QByteArray link;
        if (pageSize_ >= 20) {
            link = QByteArrayLiteral("<https://") + host_.toUtf8()
                 + QByteArrayLiteral("/api/v1/timelines/home?max_id=1>; rel=\"next\"");
        }
        return {200, page, link};
    }

    if (path.startsWith(QLatin1String("/api/v2/notifications/"))
        && path.endsWith(QLatin1String("/accounts"))) {
        return {200, toJson(QJsonArray{
                         account(QStringLiteral("2"), QStringLiteral("bob"),
                                 QStringLiteral("bob@other.example")),
                         account(QStringLiteral("3"), QStringLiteral("carol"),
                                 QStringLiteral("carol@other.example")),
                         account(QStringLiteral("4"), QStringLiteral("dan"),
                                 QStringLiteral("dan@other.example"))})};
    }
    if (path.startsWith(QLatin1String("/api/v1/follow_requests"))) {
        return followRequestsRoute(path, op);
    }
    if (path.endsWith(QLatin1String("/unread_count"))) {
        if (unreadCountMissing_) {
            return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
        }
        if (notificationCount_ > 0) {
            // What lies above the notifications marker, as a server counts.
            const int marker = markers_.value(QStringLiteral("notifications")).toInt();
            return {200, toJson(QJsonObject{
                             {QStringLiteral("count"),
                              std::min(99, std::max(0, notificationCount_ - marker))}})};
        }
        return {200, QByteArrayLiteral(R"({"count":3})")};
    }
    if (path == QLatin1String("/api/v2/notifications")
        || path == QLatin1String("/api/v1/notifications")) {
        if (notificationCount_ > 0) {
            return notificationsPage(path.startsWith(QLatin1String("/api/v2")), query);
        }
        if (path.startsWith(QLatin1String("/api/v1"))) {
            return {200, QByteArrayLiteral("[]")};
        }
        return {200, QByteArrayLiteral(R"({"notification_groups":[],"accounts":[],"statuses":[]})")};
    }

    return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
}

void MockServer::setFollowRequests(int n)
{
    followRequests_.clear();
    for (int i = 0; i < n; ++i) {
        followRequests_.append(QString::number(60 + i));
    }
}

MockServer::Route MockServer::followRequestsRoute(const QString& path, Operation op) const
{
    if (path == QLatin1String("/api/v1/follow_requests") && op == GetOperation) {
        QJsonArray out;
        for (const QString& id : std::as_const(followRequests_)) {
            const QString name = QStringLiteral("asker%1").arg(id);
            out.append(account(id, name, name + QStringLiteral("@other.example")));
        }
        return {200, toJson(out)};
    }
    const QString id = path.section(u'/', 4, 4);
    const QString answer = path.section(u'/', 5, 5);
    if (op != PostOperation || id.isEmpty()
        || (answer != QLatin1String("authorize") && answer != QLatin1String("reject"))) {
        return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    if (failFollowRequests_) {
        return {500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
    }
    followRequests_.removeAll(id);
    QJsonObject relationship;
    relationship[u"id"] = id;
    relationship[u"followed_by"] = answer == QLatin1String("authorize");
    return {200, toJson(relationship)};
}

void MockServer::setTimeline(const QList<int>& posts)
{
    timeline_ = posts;
}

void MockServer::setSilent(const QString& part)
{
    silent_ = part;
    if (part.isEmpty()) {
        const auto waiting = std::exchange(waiting_, {});
        for (const QPointer<QNetworkReply>& reply : waiting) {
            if (reply != nullptr) {
                static_cast<MockReply*>(reply.data())->answer();
            }
        }
    }
}

void MockServer::addToTimeline(const QList<int>& posts)
{
    timeline_.append(posts);
}

int MockServer::postNumber(const QString& id) const
{
    if (flavour_ == Flavour::Mastodon43) {
        return static_cast<int>(id.toLongLong() - 1000000000000000000LL);
    }
    return id.toInt();
}

MockServer::Route MockServer::worldPage(const QString& path, const QUrlQuery& query) const
{
    const bool numericIds = flavour_ != Flavour::Mastodon43;
    const int limit = query.hasQueryItem(QStringLiteral("limit"))
                          ? query.queryItemValue(QStringLiteral("limit")).toInt()
                          : 20;
    const auto bound = [&](const QString& key, int fallback) {
        return query.hasQueryItem(key) ? postNumber(query.queryItemValue(key)) : fallback;
    };
    const int maxId   = bound(QStringLiteral("max_id"), std::numeric_limits<int>::max());
    const int sinceId = bound(QStringLiteral("since_id"), std::numeric_limits<int>::min());
    const bool fromMin = query.hasQueryItem(QStringLiteral("min_id"));
    const int minId   = bound(QStringLiteral("min_id"), std::numeric_limits<int>::min());

    QList<int> sorted = timeline_;
    std::sort(sorted.begin(), sorted.end(), std::greater<>());
    const auto narrowedTo = [&query](const char* parameter) {
        return query.queryItemValue(QString::fromLatin1(parameter)) == QLatin1String("true");
    };
    const bool onlyMedia = narrowedTo("only_media");
    const bool onlyVideo = narrowedTo("only_video");
    const bool onlyShort = narrowedTo("only_short");
    sorted.removeIf([&](int n) {
        const QString kind = timelineKinds_.value(n);
        const bool video = kind == QLatin1String("video") || kind == QLatin1String("short");
        const bool media = video || kind == QLatin1String("photo")
                        || kind == QLatin1String("audio");
        return (onlyShort && kind != QLatin1String("short")) || (onlyVideo && !video) || (onlyMedia && !media);
    });

    // TimelineApiController::interests — ranked, and paged by a cursor of
    // the server's own. A max_id without one is answered with an empty page.
    const bool ranked = path.endsWith(QLatin1String("/interests"));
    int rankedFrom = 0;
    if (ranked) {
        if (query.hasQueryItem(QStringLiteral("max_id"))
            && !query.hasQueryItem(QStringLiteral("cursor"))) {
            return {200, QByteArrayLiteral("[]")};
        }
        // The most popular first: here, those whose number ends highest.
        std::ranges::stable_sort(sorted, std::greater<>(), [](int n) { return n % 10; });
        rankedFrom = query.queryItemValue(QStringLiteral("cursor")).toInt();
    }
    QList<int> picked;
    if (ranked) {
        picked = sorted.mid(rankedFrom, limit);
    } else if (fromMin) {
        // min_id: the posts immediately above it, oldest first, then served
        // newest first — Mastodon's forward paging.
        for (auto it = sorted.crbegin(); it != sorted.crend() && picked.size() < limit; ++it) {
            if (*it > minId && *it < maxId && *it > sinceId) {
                picked.prepend(*it);
            }
        }
    } else {
        for (int n : std::as_const(sorted)) {
            if (picked.size() >= limit) {
                break;
            }
            if (n < maxId && n > sinceId) {
                picked.append(n);
            }
        }
    }

    QJsonArray page;
    for (int n : std::as_const(picked)) {
        QJsonObject s = status(n, numericIds, false);
        const QString kind = timelineKinds_.value(n);
        const QJsonObject bob = account(QStringLiteral("2"), QStringLiteral("bob"),
                                        QStringLiteral("bob@other.example"));
        if (kind == QLatin1String("boost")) {
            QJsonObject boosted = status(n + 100000, numericIds, false);
            boosted[u"account"] = account(QStringLiteral("3"), QStringLiteral("carol"),
                                          QStringLiteral("carol@other.example"));
            s[u"reblog"] = boosted;
            s[u"account"] = bob;
            s[u"content"] = QString();
        } else if (kind == QLatin1String("reply")) {
            s[u"account"] = bob;
            s[u"in_reply_to_id"] = QStringLiteral("99999");
            s[u"in_reply_to_account_id"] = QStringLiteral("3");
        } else if (kind == QLatin1String("selfreply")) {
            s[u"account"] = bob;
            s[u"in_reply_to_id"] = QStringLiteral("99998");
            s[u"in_reply_to_account_id"] = QStringLiteral("2");
        } else if (kind == QLatin1String("replytome")) {
            s[u"account"] = bob;
            s[u"in_reply_to_id"] = QStringLiteral("99997");
            s[u"in_reply_to_account_id"] = QStringLiteral("1");
        } else if (kind == QLatin1String("short")) {
            s[u"media_attachments"] =
                status(n, numericIds, true).value(u"media_attachments");
        } else if (!kind.isEmpty()) {
            const bool video = kind == QLatin1String("video");
            const bool audio = kind == QLatin1String("audio");
            QJsonObject original{{QStringLiteral("width"), 1920},
                                 {QStringLiteral("height"), 1080}};
            if (video || audio) {
                original[u"duration"] = 600;
            }
            s[u"media_attachments"] = QJsonArray{QJsonObject{
                {QStringLiteral("id"), QStringLiteral("m%1").arg(n)},
                {QStringLiteral("type"), kind == QLatin1String("photo")
                                             ? QStringLiteral("image") : kind},
                {QStringLiteral("url"),
                 QStringLiteral("https://cloud.example/media/%1").arg(n)},
                {QStringLiteral("preview_url"),
                 QStringLiteral("https://cloud.example/media/%1/small").arg(n)},
                {QStringLiteral("meta"), QJsonObject{{QStringLiteral("original"), original}}}}};
        }
        page.append(s);
    }

    // NextcloudApiController::paged — `next` only when the page was full,
    // `prev` whenever it held anything.
    QByteArray link;
    if (!page.isEmpty()) {
        const auto cursor = [&](const QString& key, const QString& value, const char* rel) {
            QUrlQuery q(query);
            for (const char* used : {"max_id", "min_id", "since_id", "cursor"}) {
                q.removeAllQueryItems(QString::fromLatin1(used));
            }
            q.addQueryItem(key, value);
            QUrl url(QStringLiteral("https://%1%2").arg(host_, path));
            url.setQuery(q);
            return '<' + url.toEncoded() + ">; rel=\"" + rel + '"';
        };
        const auto idOf = [&](int n) {
            return numericIds ? QString::number(n)
                              : QString::number(1000000000000000000LL + n);
        };
        if (ranked) {
            if (rankedFrom + picked.size() < sorted.size()) {
                link = cursor(QStringLiteral("cursor"),
                              QString::number(rankedFrom + picked.size()), "next");
            }
        } else {
            if (picked.size() >= limit) {
                link = cursor(QStringLiteral("max_id"), idOf(picked.last()), "next") + ", ";
            }
            link += cursor(QStringLiteral("min_id"), idOf(picked.first()), "prev");
        }
    }
    return {200, QJsonDocument(page).toJson(QJsonDocument::Compact), link};
}

MockServer::Route MockServer::notificationsPage(bool grouped, const QUrlQuery& query) const
{
    const int limit = query.hasQueryItem(QStringLiteral("limit"))
                          ? query.queryItemValue(QStringLiteral("limit")).toInt()
                          : 40;
    const auto bound = [&](const QString& key, int fallback) {
        return query.hasQueryItem(key) ? query.queryItemValue(key).toInt() : fallback;
    };
    const int maxId   = bound(QStringLiteral("max_id"), notificationCount_ + 1);
    const int sinceId = std::max(bound(QStringLiteral("since_id"), 0),
                                 bound(QStringLiteral("min_id"), 0));
    const QStringList types = query.allQueryItemValues(QStringLiteral("types[]"));
    const auto typeOf = [this](int n) {
        if (const auto it = notificationKinds_.constFind(n); it != notificationKinds_.cend()) {
            return *it;
        }
        return n % 2 == 0 ? QStringLiteral("mention") : QStringLiteral("favourite");
    };
    // A follow and a request are about a person, not a post; a warning,
    // lost follows, a report and the year are about neither.
    const auto hasStatus = [&typeOf](int n) {
        const QString kind = typeOf(n);
        return kind != QLatin1String("follow") && kind != QLatin1String("follow_request")
            && !kind.startsWith(QLatin1String("admin.")) && kind != QLatin1String("moderation_warning")
            && kind != QLatin1String("severed_relationships") && kind != QLatin1String("annual_report");
    };

    QList<int> picked;
    for (int n = std::min(maxId - 1, notificationCount_); n > sinceId; --n) {
        if (picked.size() >= limit) {
            break;
        }
        if (types.isEmpty() || types.contains(typeOf(n))) {
            picked.append(n);
        }
    }

    const QJsonObject bob = account(QStringLiteral("2"), QStringLiteral("bob"),
                                    QStringLiteral("bob@other.example"));
    const QString when = (notificationTime_.isValid() ? notificationTime_
                                                      : QDateTime::currentDateTimeUtc())
                             .toString(Qt::ISODateWithMs);
    if (!grouped) {
        QJsonArray out;
        for (int n : std::as_const(picked)) {
            QJsonObject o;
            o[u"id"] = QString::number(n);
            o[u"type"] = typeOf(n);
            o[u"created_at"] = when;
            o[u"account"] = bob;
            if (hasStatus(n)) {
                o[u"status"] = status(n, true, false);
            }
            out.append(o);
        }
        return {200, QJsonDocument(out).toJson(QJsonDocument::Compact)};
    }
    QJsonArray groups;
    QJsonArray statuses;
    for (int n : std::as_const(picked)) {
        QJsonObject g;
        const int size = groupSizes_.value(n, 1);
        g[u"group_key"] = size > 1 ? QStringLiteral("group-%1").arg(n)
                                   : QStringLiteral("ungrouped-%1").arg(n);
        g[u"notifications_count"] = size;
        g[u"type"] = typeOf(n);
        g[u"most_recent_notification_id"] = n;   // a number, as Mastodon sends it
        g[u"page_min_id"] = QString::number(n);
        g[u"page_max_id"] = QString::number(n);
        g[u"latest_page_notification_at"] = when;
        g[u"sample_account_ids"] = size > 1
            ? QJsonArray{QStringLiteral("2"), QStringLiteral("3")}
            : QJsonArray{QStringLiteral("2")};
        if (hasStatus(n)) {
            g[u"status_id"] = QString::number(n);
            statuses.append(status(n, true, false));
        }
        groups.append(g);
    }
    QJsonObject root;
    root[u"notification_groups"] = groups;
    root[u"accounts"] = QJsonArray{bob, account(QStringLiteral("3"), QStringLiteral("carol"),
                                                QStringLiteral("carol@other.example"))};
    root[u"statuses"] = statuses;
    return {200, toJson(root)};
}

MockServer::Route MockServer::markersRoute(Operation op, const QByteArray& body) const
{
    if (markersMissing_) {
        return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    if (op == PostOperation) {
        const QUrlQuery form(QString::fromUtf8(body));
        for (const QString& timeline :
             {QStringLiteral("home"), QStringLiteral("notifications")}) {
            const QString key = timeline + QStringLiteral("[last_read_id]");
            const QString value = form.queryItemValue(key, QUrl::FullyDecoded);
            if (!value.isEmpty()) {
                markers_.insert(timeline, value);
            }
        }
    }
    QJsonObject root;
    for (auto it = markers_.constBegin(); it != markers_.constEnd(); ++it) {
        root[it.key()] = QJsonObject{
            {QStringLiteral("last_read_id"), it.value()},
            {QStringLiteral("version"), 1},
            {QStringLiteral("updated_at"),
             QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
    }
    return {200, toJson(root)};
}

MockServer::Route MockServer::announcementsRoute(const QString& path, Operation op) const
{
    if (announcementsMissing_) {
        return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    // /api/v1/announcements[/{id}/dismiss | /{id}/reactions/{emoji}]
    const QString id = path.section(u'/', 4, 4);
    const QString action = path.section(u'/', 5, 5);
    if (action == QLatin1String("dismiss") && op == PostOperation) {
        dismissedAnnouncements_.insert(id);
        return {200, QByteArrayLiteral("{}")};
    }
    if (action == QLatin1String("reactions")
        && (op == PutOperation || op == DeleteOperation)) {
        return {200, QByteArrayLiteral("{}")};
    }
    if (!id.isEmpty() || op != GetOperation) {
        return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
    }
    QJsonArray out;
    if (serveAnnouncements_) {
        const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        QJsonObject first;
        first[u"id"] = QStringLiteral("1");
        first[u"content"] = QStringLiteral(
            "<p>The server is moving on Sunday. Expect a short pause.</p>");
        first[u"published_at"] = now;
        first[u"updated_at"] = now;
        first[u"read"] = dismissedAnnouncements_.contains(QStringLiteral("1"));
        first[u"reactions"] = QJsonArray{};
        QJsonObject second;
        second[u"id"] = QStringLiteral("2");
        second[u"content"] = QStringLiteral("<p>Welcome to Example.</p>");
        second[u"published_at"] = now;
        second[u"updated_at"] = now;
        second[u"read"] = true;
        second[u"reactions"] = QJsonArray{QJsonObject{
            {QStringLiteral("name"), QStringLiteral("\U0001F44D")},
            {QStringLiteral("count"), 3},
            {QStringLiteral("me"), false}}};
        out.append(first);
        out.append(second);
    }
    return {200, QJsonDocument(out).toJson(QJsonDocument::Compact)};
}

MockServer::Route MockServer::statusRoute(const QString& path, Operation op,
                                         const QByteArray& body) const
{
    // /api/v1/statuses/{id}[/{action}]
    const QString id = path.section(u'/', 4, 4);
    const QString action = path.section(u'/', 5, 5);
    const bool numericIds = flavour_ != Flavour::Mastodon43;
    bool ok = false;
    const int n = id.toInt(&ok);
    QJsonObject s = status(ok ? n : 1, numericIds, false);
    s[u"id"] = id;

    // A single fetch is the post as the server has it now: it names the app
    // it was written with, and post 12 carries a link whose card is a route
    // of its own.
    s[u"application"] = QJsonObject{
        {QStringLiteral("name"), QStringLiteral("Aloha Social")},
        {QStringLiteral("website"), QStringLiteral("https://cloud.example/apps/social")}};
    if (n == 12) {
        s[u"content"] = QStringLiteral(
            "<p>Read <a href=\"https://news.example/story\">this</a></p>");
    }

    if (n == 13 && flavour_ != Flavour::Mastodon43) {
        // A video as PeerTubeService::videoMeta() keeps it.
        s[u"video"] = QJsonObject{
            {QStringLiteral("title"), QStringLiteral("Building a boat")}, {QStringLiteral("category"), QStringLiteral("How-To")},
            {QStringLiteral("licence"), QStringLiteral("Attribution")}, {QStringLiteral("language"), QStringLiteral("de")},
            {QStringLiteral("support"), QStringLiteral("Buy me a <b>coffee</b>: https://pay.example/me.")},
            {QStringLiteral("views"), 128}, {QStringLiteral("duration"), 754},
            {QStringLiteral("chapters"), QJsonArray{
                QJsonObject{{QStringLiteral("title"), QStringLiteral("The wood")}, {QStringLiteral("start"), 0}},
                QJsonObject{{QStringLiteral("title"), QStringLiteral("The keel")}, {QStringLiteral("start"), 62}}}}};
    }

    if (action.isEmpty() && op == GetOperation) {
        return {200, toJson(s)};
    }
    // G34 — a reaction comes back as the post with it.
    if ((action == QLatin1String("react") || action == QLatin1String("unreact")) && op == PostOperation) {
        const QString name = QUrlQuery(QString::fromUtf8(body)).queryItemValue(QStringLiteral("name"),
                                                                              QUrl::FullyDecoded);
        if (action == QLatin1String("react")) {
            s[u"reactions"] = QJsonArray{QJsonObject{{QStringLiteral("name"), name},
                                                     {QStringLiteral("count"), 1},
                                                     {QStringLiteral("me"), true}}};
        }
        return {200, toJson(s)};
    }
    if (action == QLatin1String("quotes") && op == GetOperation) {
        return {200, toJson(QJsonArray{status(900, numericIds, false)})};
    }
    // G45 — the source of a post, and its edit.
    if (action == QLatin1String("source") && op == GetOperation) {
        return {200, toJson(QJsonObject{{QStringLiteral("id"), id},
                                        {QStringLiteral("text"), QStringLiteral("Source of %1").arg(id)},
                                        {QStringLiteral("spoiler_text"), QString()}})};
    }
    if (action.isEmpty() && op == PutOperation) {
        if (failPosting_) {
            return {422, QByteArrayLiteral(R"({"error":"Validation failed"})")};
        }
        const QJsonObject payload = QJsonDocument::fromJson(body).object();
        s[u"content"] = QStringLiteral("<p>%1</p>")
                            .arg(payload.value(u"status").toString().toHtmlEscaped());
        s[u"edited_at"] = QStringLiteral("2026-12-14T12:00:00.000Z");
        return {200, toJson(s)};
    }
    if (action.isEmpty() && op == DeleteOperation) {
        if (failStatusActions_) {
            return {500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
        }
        // As Mastodon: the deleted post comes back with its source text,
        // which is what a redraft opens with.
        s[u"text"] = QStringLiteral("Source of %1").arg(id);
        return {200, toJson(s)};
    }
    if (action == QLatin1String("context") && op == GetOperation) {
        // Post 7 has a small tree: 5 above it; 701 and 703 answer it, 702
        // answers 701. Post 70 has one reply with ten answers of its own,
        // a branch long enough to fold.
        const auto reply = [numericIds](int number, int to, const QString& who) {
            QJsonObject r = status(number, numericIds, false);
            r[u"id"] = QString::number(number);
            r[u"in_reply_to_id"] = QString::number(to);
            r[u"account"] = account(who == QLatin1String("bob") ? QStringLiteral("2")
                                                                : QStringLiteral("3"),
                                    who, who + QStringLiteral("@other.example"));
            return r;
        };
        QJsonArray ancestors;
        QJsonArray descendants;
        if (n == 7) {
            QJsonObject parent = status(5, numericIds, false);
            parent[u"id"] = QStringLiteral("5");
            ancestors.append(parent);
            descendants.append(reply(701, 7, QStringLiteral("bob")));
            descendants.append(reply(702, 701, QStringLiteral("carol")));
            descendants.append(reply(703, 7, QStringLiteral("carol")));
        } else if (n == 70) {
            descendants.append(reply(7001, 70, QStringLiteral("bob")));
            for (int i = 2; i <= 11; ++i) {
                descendants.append(reply(7000 + i, 7001, QStringLiteral("carol")));
            }
        }
        QJsonObject context;
        context[u"ancestors"] = ancestors;
        context[u"descendants"] = descendants;
        return {200, toJson(context)};
    }
    if (action == QLatin1String("card") && op == GetOperation) {
        if (n != 12) {
            return {200, QByteArrayLiteral("{}")};
        }
        QJsonObject card;
        card[u"url"] = QStringLiteral("https://news.example/story");
        card[u"title"] = QStringLiteral("The story");
        card[u"description"] = QStringLiteral("What happened");
        card[u"type"] = QStringLiteral("link");
        return {200, toJson(card)};
    }
    if (action == QLatin1String("history") && op == GetOperation) {
        if (failStatusActions_) {
            return {500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
        }
        // Oldest first, as the server lists them.
        QJsonArray versions;
        const QStringList bodies{QStringLiteral("<p>The first words</p>"),
                                 QStringLiteral("<p>The first better words</p>"),
                                 QStringLiteral("<p>The better words now</p>")};
        for (qsizetype i = 0; i < bodies.size(); ++i) {
            QJsonObject v;
            v[u"content"] = bodies.at(i);
            v[u"spoiler_text"] = QString();
            v[u"sensitive"] = false;
            v[u"created_at"] = QDateTime(QDate(2026, 12, 1), QTime(10, static_cast<int>(i)),
                                         QTimeZone::UTC)
                                   .toString(Qt::ISODateWithMs);
            v[u"account"] = s[u"account"];
            v[u"media_attachments"] = QJsonArray{};
            versions.append(v);
        }
        return {200, QJsonDocument(versions).toJson(QJsonDocument::Compact)};
    }
    if ((action == QLatin1String("favourited_by") || action == QLatin1String("reblogged_by"))
        && op == GetOperation) {
        QJsonArray people{account(QStringLiteral("2"), QStringLiteral("bob"),
                                  QStringLiteral("bob@other.example"))};
        if (action == QLatin1String("favourited_by")) {
            people.append(account(QStringLiteral("3"), QStringLiteral("carol"),
                                  QStringLiteral("carol@other.example")));
        }
        return {200, QJsonDocument(people).toJson(QJsonDocument::Compact)};
    }
    static const QHash<QString, std::pair<QString, bool>> actions{
        {QStringLiteral("favourite"),   {QStringLiteral("favourited"), true}},
        {QStringLiteral("unfavourite"), {QStringLiteral("favourited"), false}},
        {QStringLiteral("reblog"),      {QStringLiteral("reblogged"), true}},
        {QStringLiteral("unreblog"),    {QStringLiteral("reblogged"), false}},
        {QStringLiteral("bookmark"),    {QStringLiteral("bookmarked"), true}},
        {QStringLiteral("unbookmark"),  {QStringLiteral("bookmarked"), false}},
        {QStringLiteral("pin"),         {QStringLiteral("pinned"), true}},
        {QStringLiteral("unpin"),       {QStringLiteral("pinned"), false}},
        {QStringLiteral("mute"),        {QStringLiteral("muted"), true}},
        {QStringLiteral("unmute"),      {QStringLiteral("muted"), false}},
    };
    if (op == PostOperation && actions.contains(action)) {
        if (failStatusActions_) {
            return {500, QByteArrayLiteral(R"({"error":"Something went wrong"})")};
        }
        const auto& [field, value] = actions.value(action);
        s[field] = value;
        return {200, toJson(s)};
    }
    return {404, QByteArrayLiteral(R"({"error":"Record not found"})")};
}

std::optional<MockServer::Route> MockServer::safetyRoute(const QString& path,
                                                        const QUrlQuery& query, Operation op,
                                                        const QByteArray& body) const
{
    const QJsonObject json = QJsonDocument::fromJson(body).object();
    const QUrlQuery form(QString::fromUtf8(body));
    // -- Filters v2 (G78, G79).
    if (path == QLatin1String("/api/v2/filters")) {
        if (op == GetOperation) {
            return Route{200, toJson(filters_)};
        }
        if (op == PostOperation) {
            QJsonObject f{{QStringLiteral("id"), QString::number(nextFilter_++)},
                          {QStringLiteral("title"), json.value(u"title")},
                          {QStringLiteral("context"), json.value(u"context")},
                          {QStringLiteral("filter_action"), json.value(u"filter_action").toString(QStringLiteral("warn"))},
                          {QStringLiteral("statuses"), QJsonArray{}}};
            QJsonArray keywords;
            int k = 1;
            for (const QJsonValue& v : json.value(u"keywords_attributes").toArray()) {
                keywords.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("k%1").arg(k++)},
                                            {QStringLiteral("keyword"), v.toObject().value(u"keyword")},
                                            {QStringLiteral("whole_word"), v.toObject().value(u"whole_word")}});
            }
            f[u"keywords"] = keywords;
            filters_.append(f);
            return Route{200, toJson(f)};
        }
    }
    if (path.startsWith(QLatin1String("/api/v2/filters/"))) {
        const QString id = path.section(u'/', 4, 4);
        for (qsizetype i = 0; i < filters_.size(); ++i) {
            QJsonObject f = filters_.at(i).toObject();
            if (f.value(u"id").toString() != id) {
                continue;
            }
            if (path.endsWith(QLatin1String("/statuses")) && op == PostOperation) {
                QJsonArray statuses = f.value(u"statuses").toArray();
                statuses.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("fs%1").arg(statuses.size() + 1)},
                                            {QStringLiteral("status_id"), json.value(u"status_id")}});
                f[u"statuses"] = statuses;
                filters_[i] = f;
                return Route{200, toJson(statuses.last().toObject())};
            }
            if (op == DeleteOperation) {
                filters_.removeAt(i);
                return Route{200, QByteArrayLiteral("{}")};
            }
            if (op == PutOperation) {
                f[u"title"] = json.value(u"title");
                f[u"filter_action"] = json.value(u"filter_action");
                f[u"context"] = json.value(u"context");
                filters_[i] = f;
                return Route{200, toJson(f)};
            }
            return Route{200, toJson(f)};
        }
        return Route{404, QByteArrayLiteral(R"({"error":"Record not found"})")};
    }
    // -- Hashtags (G75).
    if (path == QLatin1String("/api/v1/followed_tags") && op == GetOperation) {
        QJsonArray tags;
        for (const QString& t : std::as_const(followedTags_)) {
            tags.append(QJsonObject{{QStringLiteral("name"), t}, {QStringLiteral("following"), true}});
        }
        return Route{200, toJson(tags)};
    }
    if (path.startsWith(QLatin1String("/api/v1/tags/"))) {
        const QString name = path.section(u'/', 4, 4);
        const QString action = path.section(u'/', 5, 5);
        if (action == QLatin1String("follow") && op == PostOperation && !followedTags_.contains(name)) {
            followedTags_.append(name);
        } else if (action == QLatin1String("unfollow") && op == PostOperation) {
            followedTags_.removeAll(name);
        }
        return Route{200, toJson(QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("following"), followedTags_.contains(name)},
            {QStringLiteral("history"), QJsonArray{QJsonObject{{QStringLiteral("uses"), QStringLiteral("12")},
                                                               {QStringLiteral("accounts"), QStringLiteral("5")}}}}})};
    }
    // -- Lists (G76).
    if (path == QLatin1String("/api/v1/lists")) {
        if (op == GetOperation) {
            return Route{200, toJson(lists_)};
        }
        if (op == PostOperation) {
            const QString title = json.isEmpty() ? form.queryItemValue(QStringLiteral("title"))
                                                 : json.value(u"title").toString();
            QJsonObject l{{QStringLiteral("id"), QStringLiteral("L%1").arg(lists_.size() + 1)},
                          {QStringLiteral("title"), title},
                          {QStringLiteral("replies_policy"), QStringLiteral("list")},
                          {QStringLiteral("exclusive"), false}};
            lists_.append(l);
            return Route{200, toJson(l)};
        }
    }
    if (path.startsWith(QLatin1String("/api/v1/lists/"))) {
        const QString id = path.section(u'/', 4, 4);
        if (path.endsWith(QLatin1String("/accounts"))) {
            QStringList ids = query.queryItemValue(QStringLiteral("account_ids[]")).split(u',', Qt::SkipEmptyParts);
            for (const QJsonValue& v : json.value(u"account_ids").toArray()) {
                ids.append(v.toString());
            }
            ids += form.allQueryItemValues(QStringLiteral("account_ids[]"));
            if (op == GetOperation) {
                QJsonArray people;
                for (const QString& member : listMembers_.value(id)) {
                    people.append(QJsonObject{{QStringLiteral("id"), member},
                                              {QStringLiteral("username"), QStringLiteral("member%1").arg(member)},
                                              {QStringLiteral("acct"), QStringLiteral("member%1").arg(member)},
                                              {QStringLiteral("display_name"), QStringLiteral("Member %1").arg(member)}});
                }
                return Route{200, toJson(people)};
            }
            if (op == PostOperation) {
                for (const QString& member : std::as_const(ids)) {
                    if (!listMembers_[id].contains(member)) {
                        listMembers_[id].append(member);
                    }
                }
                return Route{200, QByteArrayLiteral("{}")};
            }
            if (op == DeleteOperation) {
                for (const QString& member : std::as_const(ids)) {
                    listMembers_[id].removeAll(member);
                }
                return Route{200, QByteArrayLiteral("{}")};
            }
        }
        for (qsizetype i = 0; i < lists_.size(); ++i) {
            QJsonObject l = lists_.at(i).toObject();
            if (l.value(u"id").toString() != id) {
                continue;
            }
            if (op == PutOperation) {
                for (const char* key : {"title", "replies_policy", "exclusive"}) {
                    const QString k = QString::fromLatin1(key);
                    if (json.contains(k)) {
                        l[k] = json.value(k);
                    } else if (form.hasQueryItem(k)) {
                        l[k] = k == QLatin1String("exclusive")
                                   ? QJsonValue(form.queryItemValue(k) == QLatin1String("true"))
                                   : QJsonValue(form.queryItemValue(k));
                    }
                }
                lists_[i] = l;
            } else if (op == DeleteOperation) {
                lists_.removeAt(i);
                return Route{200, QByteArrayLiteral("{}")};
            }
            return Route{200, toJson(l)};
        }
    }
    // -- The notification policy and filtered requests (G69).
    if (path == QLatin1String("/api/v2/notifications/policy")) {
        if (policy_.isEmpty()) {
            policy_ = QJsonObject{{QStringLiteral("for_not_following"), QStringLiteral("accept")},
                                  {QStringLiteral("for_not_followers"), QStringLiteral("accept")},
                                  {QStringLiteral("for_new_accounts"), QStringLiteral("filter")},
                                  {QStringLiteral("for_private_mentions"), QStringLiteral("filter")},
                                  {QStringLiteral("for_limited_accounts"), QStringLiteral("filter")}};
        }
        if (op != GetOperation) {
            for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
                policy_[it.key()] = it.value();
            }
        }
        QJsonObject out = policy_;
        out[u"summary"] = QJsonObject{{QStringLiteral("pending_requests_count"), static_cast<int>(filteredRequests_.size())},
                                      {QStringLiteral("pending_notifications_count"), static_cast<int>(filteredRequests_.size()) * 2}};
        return Route{200, toJson(out)};
    }
    if (path == QLatin1String("/api/v1/notifications/requests") && op == GetOperation) {
        return Route{200, toJson(filteredRequests_)};
    }
    if (path.startsWith(QLatin1String("/api/v1/notifications/requests/")) && op == PostOperation) {
        const QString id = path.section(u'/', 5, 5);
        for (qsizetype i = 0; i < filteredRequests_.size(); ++i) {
            if (filteredRequests_.at(i).toObject().value(u"id").toString() == id) {
                filteredRequests_.removeAt(i);
                break;
            }
        }
        return Route{200, QByteArrayLiteral("{}")};
    }
    // -- Reports (G93).
    if (path == QLatin1String("/api/v1/reports") && op == PostOperation) {
        return Route{200, QByteArrayLiteral(R"({"id":"r1","category":"other"})")};
    }
    return std::nullopt;
}

void MockServer::setFilteredRequests(int count)
{
    filteredRequests_ = QJsonArray{};
    for (int i = 1; i <= count; ++i) {
        filteredRequests_.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("q%1").arg(i)},
            {QStringLiteral("notifications_count"), QString::number(i + 1)},
            {QStringLiteral("account"), QJsonObject{{QStringLiteral("id"), QStringLiteral("9%1").arg(i)},
                                                    {QStringLiteral("username"), QStringLiteral("stranger%1").arg(i)},
                                                    {QStringLiteral("acct"), QStringLiteral("stranger%1@elsewhere.example").arg(i)},
                                                    {QStringLiteral("display_name"), QStringLiteral("Stranger %1").arg(i)}}},
            {QStringLiteral("last_status"), QJsonObject{{QStringLiteral("content"), QStringLiteral("<p>Hello there, number %1</p>").arg(i)}}}});
    }
}

MockServer::Route MockServer::createStatus(const QByteArray& body) const
{
    if (failPosting_) {
        return {422, QByteArrayLiteral(R"({"error":"Validation failed: Text can't be blank"})")};
    }
    const QJsonObject payload = QJsonDocument::fromJson(body).object();
    const int number = 9999 + created_++;
    QJsonObject s = status(number, flavour_ != Flavour::Mastodon43, false);
    s[u"id"] = QString::number(number);
    s[u"content"] = QStringLiteral("<p>%1</p>")
                        .arg(payload.value(u"status").toString().toHtmlEscaped());
    s[u"visibility"] = payload.value(u"visibility").toString(QStringLiteral("public"));
    s[u"spoiler_text"] = payload.value(u"spoiler_text").toString();
    if (payload.contains(u"in_reply_to_id")) {
        s[u"in_reply_to_id"] = payload.value(u"in_reply_to_id");
    }
    return {200, toJson(s)};
}

MockServer::Route MockServer::searchResults(const QUrlQuery& query) const
{
    const QString q = query.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded);
    const bool numericIds = flavour_ != Flavour::Mastodon43;
    QJsonArray accounts;
    QJsonArray statuses;

    const QUrl asUrl(q);
    if (asUrl.isValid() && !asUrl.host().isEmpty()) {
        // 02 §3 — a resolve=true search for a URL answers with the one
        // object at that address, or nothing. Only `…/@name/<number>` (a
        // post) and `…/@name` (a profile) are known here; anything else is
        // "not on the fediverse".
        const QStringList segments = asUrl.path().split(u'/', Qt::SkipEmptyParts);
        const bool resolve = query.queryItemValue(QStringLiteral("resolve"))
                             == QLatin1String("true");
        if (resolve && !segments.isEmpty() && segments.front().startsWith(u'@')) {
            bool isNumber = false;
            const int n = segments.size() == 2 ? segments.at(1).toInt(&isNumber) : 0;
            if (segments.size() == 2 && isNumber) {
                QJsonObject s = status(900 + n, numericIds, false);
                s[u"url"] = q;
                statuses.append(s);
            } else if (segments.size() == 1) {
                QJsonObject a = account(QStringLiteral("77"), segments.front().mid(1),
                                        segments.front().mid(1) + u'@' + asUrl.host());
                a[u"url"] = q;
                accounts.append(a);
            }
        }
    } else if (!q.isEmpty()) {
        accounts.append(account(QStringLiteral("1"), QStringLiteral("alice"),
                                QStringLiteral("alice")));
        for (int i = 1; i <= 3; ++i) {
            statuses.append(status(800 + i, numericIds, false));
        }
    }
    QJsonObject root;
    root[u"accounts"] = accounts;
    root[u"statuses"] = statuses;
    root[u"hashtags"] = QJsonArray{};
    return {200, toJson(root)};
}

QList<MockServer::LoggedRequest> MockServer::requestsTo(const QByteArray& method,
                                                       const QString& suffix) const
{
    QList<LoggedRequest> out;
    for (const LoggedRequest& r : requests_) {
        if (r.method == method && r.url.path().endsWith(suffix)) {
            out.append(r);
        }
    }
    return out;
}

QNetworkReply* MockServer::createRequest(Operation op, const QNetworkRequest& request,
                                         QIODevice* outgoing)
{
    const QUrl url = request.url();
    requestLog_.append(url.toString());
    LoggedRequest logged;
    switch (op) {
    case GetOperation:    logged.method = "GET"; break;
    case PostOperation:   logged.method = "POST"; break;
    case PutOperation:    logged.method = "PUT"; break;
    case DeleteOperation: logged.method = "DELETE"; break;
    default:
        logged.method = request.attribute(QNetworkRequest::CustomVerbAttribute)
                            .toByteArray();
        break;
    }
    logged.url = url;
    if (outgoing != nullptr && outgoing->isOpen()) {
        // The body device is the caller's; read it without consuming it.
        logged.body = outgoing->peek(outgoing->bytesAvailable());
    }
    logged.authorization = request.rawHeader("Authorization");
    logged.idempotencyKey = request.rawHeader("Idempotency-Key");
    logged.ifMatch = request.rawHeader("If-Match");
    logged.ifNoneMatch = request.rawHeader("If-None-Match");
    requests_.append(logged);

    if (offline_) {
        return new MockReply(op, request, 0, {}, {}, "application/json", this);
    }

    if (const auto prepared = preparedRoute(logged.method, url.path())) {
        return new MockReply(op, request, prepared->status, prepared->body, {},
                             "application/json", this);
    }

    if (rejectTokens_ && !logged.authorization.isEmpty()) {
        return new MockReply(op, request, 401,
                             QByteArrayLiteral(R"({"error":"The access token is invalid"})"),
                             {}, "application/json", this);
    }

    // A request to any other host is a bug the test should catch, not
    // something the mock quietly serves — 06 §3's origin-host rule.
    if (url.host() != host_ && !url.host().isEmpty()) {
        return new MockReply(op, request, 599,
                             QByteArrayLiteral(R"({"error":"wrong host"})"), {},
                             "application/json", this);
    }

    if (const auto given = given_.constFind(logged.method + ' ' + url.path().toUtf8()); given != given_.constEnd()) {
        const bool refused = given->access == Access::Token && !logged.authorization.startsWith("Bearer ");
        return new MockReply(op, request, refused ? 401 : given->status,
                             refused ? QByteArrayLiteral(R"({"error":"The access token is invalid"})") : given->body,
                             {}, "application/json", this);
    }

    caller_ = tokenAccounts_.value(logged.authorization.sliced(
                                       std::min<qsizetype>(7, logged.authorization.size())),
                                   {QStringLiteral("1"), QStringLiteral("alice")});
    if (const auto media = mediaRoute(url.path(), logged)) {
        return new MockReply(op, request, media->status, media->body, media->link,
                             media->contentType, this);
    }
    if (const auto dav = davRoute(url, logged)) {
        auto* reply = new MockReply(op, request, dav->status, dav->body, {}, dav->contentType, this);
        if (!dav->etag.isEmpty()) {
            reply->setETag(dav->etag);
        }
        return reply;
    }
    if (const auto social = socialRoute(url.path(), QUrlQuery(url), logged)) {
        const bool silent = !silent_.isEmpty() && url.path().contains(silent_);
        auto* reply = new MockReply(op, request, social->status, social->body, social->link,
                                    social->contentType, this, silent);
        if (silent) waiting_.append(reply);
        return reply;
    }
    if (const auto accounts = accountsRoute(url.path(), QUrlQuery(url), logged.method,
                                            logged.body)) {
        return new MockReply(op, request, accounts->status, accounts->body, accounts->link,
                             accounts->contentType, this);
    }
    if (const auto stories = storiesRoute(url.path(), QUrlQuery(url), logged.method, logged.body,
                                          logged.authorization)) {
        return new MockReply(op, request, stories->status, stories->body, stories->link,
                             stories->contentType, this);
    }
    if (const auto wellbeing = wellbeingRoute(url.path(), logged.method, logged.body)) {
        return new MockReply(op, request, wellbeing->status, wellbeing->body,
                             wellbeing->link, wellbeing->contentType, this);
    }
    Route route = resolve(url.path(), QUrlQuery(url), op, logged.body);
    if ((flavour_ == Flavour::NextcloudRewritten || flavour_ == Flavour::NextcloudNoRewrite)
        && logged.authorization.startsWith("Bearer ") && route.status >= 200 && route.status < 300
        && social(QStringLiteral("counts")).toObject().value(u"hide").toBool()) {
        const auto doc = QJsonDocument::fromJson(route.body);
        if (doc.isArray()) route.body = QJsonDocument(stripStatusCounts(doc.array()).toArray()).toJson(QJsonDocument::Compact);
        else if (doc.isObject()) route.body = QJsonDocument(stripStatusCounts(doc.object()).toObject()).toJson(QJsonDocument::Compact);
    }
    const bool silent = !silent_.isEmpty() && url.path().contains(silent_);
    auto* reply = new MockReply(op, request, route.status, route.body, route.link,
                                route.contentType, this, silent);
    if (silent) {
        waiting_.append(reply);
    }
    return reply;
}

}  // namespace aloha::network::testing
