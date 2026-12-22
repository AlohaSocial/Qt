// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ApiCall.h"

#include "aloha/network/Endpoint.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace aloha::ui {

ApiCall::ApiCall(network::ApiClient* client, const QString& method, const QString& path,
                 const QVariant& body, QObject* parent, network::Endpoint::Auth auth)
    : QObject(parent)
{
    network::Endpoint e;
    e.auth = auth;
    const QString verb = method.toUpper();
    e.method = verb == QLatin1String("POST")   ? network::Endpoint::Method::Post
             : verb == QLatin1String("PUT")    ? network::Endpoint::Method::Put
             : verb == QLatin1String("PATCH")  ? network::Endpoint::Method::Patch
             : verb == QLatin1String("DELETE") ? network::Endpoint::Method::Delete
                                               : network::Endpoint::Method::Get;
    // The path may carry its own query ("api/v1/statistics?days=30").
    QString route = path;
    if (route.startsWith(u'/')) {
        route.remove(0, 1);
    }
    if (const qsizetype q = route.indexOf(u'?'); q >= 0) {
        e.query = QUrlQuery(route.mid(q + 1));
        route = route.left(q);
    }
    e.path = route;
    if (body.isValid() && !body.isNull()) {
        e.withJsonBody(QJsonObject::fromVariantMap(body.toMap()));
    }
    if (client == nullptr) {
        QTimer::singleShot(0, this, [this] {
            Q_EMIT finished(false, {}, tr("Not signed in"));
            deleteLater();
        });
        return;
    }
    client->send(e).then(this, [this](const network::Result<network::Response>& r) {
        if (!r) {
            Q_EMIT finished(false, {}, r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                         : r.error().serverMessage);
        } else {
            const QJsonDocument doc = QJsonDocument::fromJson(r->body);
            const QVariant data = doc.isNull() ? QVariant(QString::fromUtf8(r->body)) : doc.toVariant();
            Q_EMIT finished(true, data, {});
        }
        deleteLater();
    });
}

}  // namespace aloha::ui
