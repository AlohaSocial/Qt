// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ApiCall.h"

#include "aloha/network/Endpoint.h"

#include <QFuture>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QPromise>
#include <QSaveFile>
#include <QStringDecoder>
#include <QThreadPool>
#include <QTimer>

#include <memory>
#include <utility>

namespace aloha::ui {
namespace {

network::Endpoint endpointFor(const QString& method, const QString& path, const QVariant& body,
                              network::Endpoint::Auth auth)
{
    network::Endpoint e;
    e.auth = auth;
    const QString verb = method.toUpper();
    e.method = verb == QLatin1String("POST")   ? network::Endpoint::Method::Post
             : verb == QLatin1String("PUT")    ? network::Endpoint::Method::Put
             : verb == QLatin1String("PATCH")  ? network::Endpoint::Method::Patch
             : verb == QLatin1String("DELETE") ? network::Endpoint::Method::Delete
                                               : network::Endpoint::Method::Get;
    // The path may carry its own query ("api/v1/accounts?limit=30").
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
    return e;
}

}  // namespace

QString ApiCall::readable(const network::ApiError& error, const network::Endpoint& endpoint)
{
    using Kind = network::ApiError::Kind;
    const bool login = endpoint.auth == network::Endpoint::Auth::NextcloudLogin;
    if (login && error.kind == Kind::Unauthorised) {
        // A password typed for this one request, or the app password the
        // connection holds: only the first can be typed again.
        return !endpoint.password.isEmpty()
                   ? tr("Your Nextcloud didn't accept the password. With two-factor sign-in it only works "
                        "in the browser.")
                   : tr("Your Nextcloud no longer accepts this connection. Connect it again in Settings.");
    }
    if (!error.serverMessage.isEmpty()) {
        return error.serverMessage;
    }
    switch (error.kind) {
    case Kind::Transport:    return tr("Your server can't be reached.");
    case Kind::Cancelled:    return tr("Stopped.");
    case Kind::RateLimited:  return tr("That was often enough for now. Try again in a while.");
    case Kind::Unauthorised: return tr("Your server refused the sign-in.");
    case Kind::Decode:       return tr("Your server's answer couldn't be read.");
    default: break;
    }
    return error.httpStatus == 404 ? tr("Your server doesn't have this.")
                                   : tr("Your server answered with an error (%1).").arg(error.httpStatus);
}

QVariant ApiCall::read(const QByteArray& body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isNull()) {
        return doc.toVariant();
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(body);
    return utf8.hasError() ? QVariant(body) : QVariant(text);
}

ApiCall::ApiCall(network::ApiClient* client, const QString& method, const QString& path,
                 const QVariant& body, QObject* parent, network::Endpoint::Auth auth)
    : QObject(parent)
{
    start(client, endpointFor(method, path, body, auth));
}

ApiCall::ApiCall(network::ApiClient* client, const network::Endpoint& endpoint, QObject* parent, Shape shape)
    : QObject(parent), shape_(std::move(shape))
{
    start(client, endpoint);
}

ApiCall::ApiCall(network::ApiClient* client, const network::Endpoint& endpoint, const QString& file,
                 QObject* parent)
    : QObject(parent), file_(file)
{
    start(client, endpoint);
}

ApiCall::ApiCall(network::ApiClient* client, Prepare prepare, QObject* parent, Shape shape)
    : QObject(parent), shape_(std::move(shape)), starting_(false)
{
    using Prepared = std::expected<network::Endpoint, QString>;
    auto promise = std::make_shared<QPromise<Prepared>>();
    promise->future().then(this, [this, client = QPointer(client)](const Prepared& endpoint) {
        if (endpoint) {
            start(client, *endpoint);
        } else {
            finish(false, {}, endpoint.error());
        }
    });
    promise->start();
    QThreadPool::globalInstance()->start([promise, prepare = std::move(prepare)] {
        promise->addResult(prepare());
        promise->finish();
    });
}

void ApiCall::finish(bool ok, const QVariant& data, const QString& error)
{
    if (starting_) {
        // Refused before anything was sent, and the caller has not had the
        // call to listen to yet.
        QTimer::singleShot(0, this, [this, ok, data, error] { finish(ok, data, error); });
        return;
    }
    Q_EMIT finished(ok, data, error);
    deleteLater();
}

void ApiCall::start(network::ApiClient* client, const network::Endpoint& endpoint)
{
    if (client == nullptr) {
        finish(false, {}, tr("Not signed in"));
        starting_ = false;
        return;
    }
    client->send(endpoint).then(this, [this, endpoint](const network::Result<network::Response>& r) {
        if (!r) {
            status_ = r.error().httpStatus;
            code_ = r.error().code;
            needsNextcloud_ = r.error().kind == network::ApiError::Kind::NeedsNextcloud;
            finish(false, {}, readable(r.error(), endpoint));
            return;
        }
        status_ = r->status;
        if (!file_.isEmpty()) {
            QSaveFile out(file_);
            const bool written = out.open(QIODevice::WriteOnly) && out.write(r->body) == r->body.size()
                              && out.commit();
            finish(written, file_, written ? QString() : tr("Couldn't write the file"));
            return;
        }
        const QVariant data = read(r->body);
        finish(true, shape_ ? shape_(data) : data, {});
    });
    starting_ = false;
}

}  // namespace aloha::ui
