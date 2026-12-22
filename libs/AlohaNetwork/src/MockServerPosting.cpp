// SPDX-License-Identifier: GPL-3.0-or-later
// MockServer — what writing a post needs: answers prepared by a test, and
// media as Nextcloud Social serves it (lib/Controller/MediaApiController).
#include "aloha/network/testing/MockServer.h"

#include <QJsonDocument>

namespace aloha::network::testing {

QList<QJsonObject> MockServer::sentPosts() const
{
    QList<QJsonObject> out;
    for (const LoggedRequest& r : requestsTo("POST", QStringLiteral("/api/v1/statuses"))) {
        out.append(QJsonDocument::fromJson(r.body).object());
    }
    return out;
}

std::optional<MockServer::Route> MockServer::preparedRoute(const QByteArray& method,
                                                           const QString& path)
{
    for (qsizetype i = 0; i < prepared_.size(); ++i) {
        Prepared& p = prepared_[i];
        if (p.method != method || !path.endsWith(p.suffix)) {
            continue;
        }
        const Route route(p.status, p.body);
        if (--p.times <= 0) {
            prepared_.removeAt(i);
        }
        return route;
    }
    return std::nullopt;
}

std::optional<MockServer::Route> MockServer::mediaRoute(const QString& path,
                                                        const LoggedRequest& request) const
{
    const auto attachment = [](const QString& id) {
        return QJsonDocument(QJsonObject{
                   {QStringLiteral("id"), id},
                   {QStringLiteral("type"), QStringLiteral("image")},
                   {QStringLiteral("url"), QStringLiteral("https://cloud.example/media/%1.jpg").arg(id)},
                   {QStringLiteral("preview_url"),
                    QStringLiteral("https://cloud.example/media/%1.jpg").arg(id)},
                   {QStringLiteral("description"), QJsonValue::Null}})
            .toJson(QJsonDocument::Compact);
    };
    const qsizetype at = path.indexOf(QLatin1String("/api/"));
    const QString route = at < 0 ? path : path.mid(at);
    if (route == QLatin1String("/api/v1/media/from-file") && request.method == "POST") {
        // Files are the person's own: only their Nextcloud login reaches
        // them, never an app's token.
        if (!request.authorization.startsWith("Basic ")) {
            return Route(403, QByteArrayLiteral(R"({"error":"This action needs your Nextcloud login"})"));
        }
        return Route(200, attachment(QString::number(801 + uploaded_++)));
    }
    if ((route == QLatin1String("/api/v2/media") || route == QLatin1String("/api/v1/media")
         || route == QLatin1String("/api/v1/media/from-gif"))
        && request.method == "POST") {
        return Route(200, attachment(QString::number(801 + uploaded_++)));
    }
    if (route == QLatin1String("/api/v1/stories") && request.method == "POST") {
        return Route(200, QByteArrayLiteral(R"({"id":"61","caption":"","duration":5})"));
    }
    if (route.startsWith(QLatin1String("/api/v1/media/"))
        && (request.method == "GET" || request.method == "PUT")) {
        return Route(200, attachment(route.section(u'/', 4, 4)));
    }
    return std::nullopt;
}

}  // namespace aloha::network::testing
