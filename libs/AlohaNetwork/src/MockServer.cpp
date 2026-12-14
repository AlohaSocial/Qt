// SPDX-License-Identifier: MIT
#include "aloha/network/testing/MockServer.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTimer>
#include <QUrlQuery>

namespace aloha::network::testing {
namespace {

/// A QNetworkReply that yields a canned payload on the next event-loop turn,
/// so callers see the same asynchrony a real reply has.
class MockReply : public QNetworkReply {
public:
    MockReply(QNetworkAccessManager::Operation op, const QNetworkRequest& request,
              int status, QByteArray body, const QByteArray& link,
              const QByteArray& contentType, QObject* parent)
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
        }
        open(ReadOnly | Unbuffered);
        QTimer::singleShot(0, this, [this] {
            if (!body_.isEmpty()) {
                Q_EMIT readyRead();
            }
            Q_EMIT finished();
        });
    }

    void abort() override { setError(OperationCanceledError, QStringLiteral("aborted")); }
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

QByteArray MockServer::timelinePage(const QUrlQuery& query) const
{
    const bool numericIds = flavour_ != Flavour::Mastodon43;
    const bool onlyVideo =
        query.queryItemValue(QStringLiteral("only_video")) == QLatin1String("true");
    const int limit = query.hasQueryItem(QStringLiteral("limit"))
                          ? query.queryItemValue(QStringLiteral("limit")).toInt()
                          : 20;
    const int count = std::min(limit, pageSize_);

    QJsonArray page;
    for (int i = 0; i < count; ++i) {
        QJsonObject s = status(i + 1, numericIds, onlyVideo);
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

MockServer::Route MockServer::resolve(const QString& rawPath, const QUrlQuery& query,
                                      Operation op) const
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

    // ---- Extension probes — 02 §3 ----------------------------------------
    const bool hasExtensions = flavour_ == Flavour::NextcloudRewritten
                            || flavour_ == Flavour::NextcloudNoRewrite
                            || flavour_ == Flavour::MalformedEntities;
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

    // ---- Timelines --------------------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1/timelines/"))) {
        // 02 §3 — only_video/only_news are Nextcloud Social's own; a server
        // without them answers 422 rather than silently ignoring the filter.
        const bool wantsExtensionFilter =
            query.hasQueryItem(QStringLiteral("only_video"))
            || query.hasQueryItem(QStringLiteral("only_news"));
        if (wantsExtensionFilter && !hasExtensions) {
            return {422, QByteArrayLiteral(R"({"error":"Unknown parameter"})")};
        }
        const QByteArray body = timelinePage(query);
        QByteArray link;
        if (pageSize_ >= 20) {
            link = QByteArrayLiteral("<https://") + host_.toUtf8()
                 + QByteArrayLiteral("/api/v1/timelines/home?max_id=1>; rel=\"next\"");
        }
        return {200, body, link};
    }

    if (path == QLatin1String("/api/v2/notifications")
        || path == QLatin1String("/api/v1/notifications")) {
        return {200, QByteArrayLiteral(R"({"notification_groups":[],"accounts":[],"statuses":[]})")};
    }
    if (path.endsWith(QLatin1String("/unread_count"))) {
        return {200, QByteArrayLiteral(R"({"count":3})")};
    }

    return {404, QByteArrayLiteral(R"({"error":"Not Found"})")};
}

QNetworkReply* MockServer::createRequest(Operation op, const QNetworkRequest& request,
                                         QIODevice* outgoing)
{
    const QUrl url = request.url();
    requestLog_.append(url.toString());
    switch (op) {
    case GetOperation:    lastMethod_ = QByteArrayLiteral("GET"); break;
    case PostOperation:   lastMethod_ = QByteArrayLiteral("POST"); break;
    case PutOperation:    lastMethod_ = QByteArrayLiteral("PUT"); break;
    case DeleteOperation: lastMethod_ = QByteArrayLiteral("DELETE"); break;
    case HeadOperation:   lastMethod_ = QByteArrayLiteral("HEAD"); break;
    case CustomOperation:
        lastMethod_ = request.attribute(QNetworkRequest::CustomVerbAttribute).toByteArray();
        break;
    case UnknownOperation: lastMethod_.clear(); break;
    }
    lastBody_ = outgoing != nullptr ? outgoing->readAll() : QByteArray{};

    // A request to any other host is a bug the test should catch, not
    // something the mock quietly serves — 06 §3's origin-host rule.
    if (url.host() != host_ && !url.host().isEmpty()) {
        return new MockReply(op, request, 599,
                             QByteArrayLiteral(R"({"error":"wrong host"})"), {},
                             "application/json", this);
    }

    if (const auto wellbeing = wellbeingRoute(url.path(), lastMethod_, lastBody_)) {
        return new MockReply(op, request, wellbeing->status, wellbeing->body,
                             wellbeing->link, wellbeing->contentType, this);
    }
    const Route route = resolve(url.path(), QUrlQuery(url), op);
    return new MockReply(op, request, route.status, route.body, route.link,
                         route.contentType, this);
}

}  // namespace aloha::network::testing
