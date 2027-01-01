// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/ApiClient.h"

#include "aloha/network/NetworkManager.h"
#include "aloha/platform/AppIdentity.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPromise>
#include <QTimer>

#include <memory>

namespace aloha::network {
namespace {

constexpr auto kIdempotencyMarker = "__idempotency";

QString errorBodyMessage(const QByteArray& body)
{
    // 02 §5 — a 422's message is shown verbatim after a lead-in. The server
    // knows why it refused, and paraphrasing loses that.
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject()) {
        return {};
    }
    const QJsonObject o = doc.object();
    QString message = o.value(u"error").toString();
    const QString description = o.value(u"error_description").toString();
    if (!description.isEmpty()) {
        message = message.isEmpty() ? description
                                    : message + QStringLiteral(" — ") + description;
    }
    // Nextcloud's own refusals (not signed in, password not confirmed) come
    // from the server underneath, under another name.
    return message.isEmpty() ? o.value(u"message").toString() : message;
}

template <typename T>
QFuture<Result<T>> readyFuture(Result<T> value)
{
    QPromise<Result<T>> promise;
    QFuture<Result<T>> future = promise.future();
    promise.start();
    promise.addResult(std::move(value));
    promise.finish();
    return future;
}

}  // namespace

QJsonDocument Response::json() const { return QJsonDocument::fromJson(body); }
QJsonObject   Response::object() const { return json().object(); }
QJsonArray    Response::array() const { return json().array(); }

ApiClient::ApiClient(QObject* parent) : QObject(parent) {}

ApiClient::~ApiClient()
{
    if (ownsManager_) {
        delete nam_;
    }
}

void ApiClient::ensureManager()
{
    if (nam_ != nullptr) {
        return;
    }
    nam_ = makeNetworkManager();
    ownsManager_ = true;
}

void ApiClient::setNetworkAccessManager(QNetworkAccessManager* manager)
{
    if (ownsManager_) {
        delete nam_;
    }
    nam_ = manager;
    ownsManager_ = false;
}

QNetworkAccessManager* ApiClient::networkAccessManager()
{
    // Made on demand, so nobody is ever handed a null one.
    ensureManager();
    return nam_;
}

void ApiClient::setNextcloudLogin(const QString& user, const QString& appPassword)
{
    nextcloudUser_ = user;
    nextcloudPassword_ = appPassword;
}

void ApiClient::setApiBase(const QUrl& base)
{
    const QUrl previous = apiBase_;
    apiBase_ = base;
    // 03 §2 — the base always ends in '/', so Endpoint::resolve concatenates
    // rather than replacing the last path segment.
    if (!apiBase_.path().endsWith(u'/')) {
        apiBase_.setPath(apiBase_.path() + u'/');
    }
    if (previous != apiBase_) Q_EMIT accountContextChanged();
}

void ApiClient::setAccessToken(const QString& token)
{
    const bool changed = token_ != token;
    token_ = token;
    authFailureReported_ = false;
    if (changed) Q_EMIT accountContextChanged();
}

QNetworkRequest ApiClient::buildRequest(const QUrl& url, Endpoint::Auth auth,
                                        const QString& password) const
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
    // 03 §2 — a cross-origin redirect during a request is not followed: a
    // server that bounces us elsewhere is not one to hand a bearer token to.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", platform::userAgent());
    // The credentials go to the account's own server and nowhere else: an
    // address out of a reply (a Link header, the streaming probe) may name
    // any host.
    if (!isSameOrigin(url, apiBase_)) {
        return request;
    }
    if (auth == Endpoint::Auth::NextcloudLogin) {
        request.setRawHeader("Authorization",
                             "Basic " + (nextcloudUser_ + u':' + (password.isEmpty() ? nextcloudPassword_ : password))
                                            .toUtf8().toBase64());
        // Nextcloud's own mark of a request no web page could have made.
        request.setRawHeader("OCS-APIRequest", "true");
    } else if (!token_.isEmpty()) {
        request.setRawHeader("Authorization",
                             QByteArrayLiteral("Bearer ") + token_.toUtf8());
    }
    return request;
}

QFuture<Result<Response>> ApiClient::get(const QUrl& absolute, Endpoint::Auth auth)
{
    QUrl url = absolute;
    // A server behind a proxy that ends TLS may write http:// links to
    // itself; followed as they are, they would lose the encryption.
    if (url.scheme() == QLatin1String("http") && apiBase_.scheme() == QLatin1String("https")
        && url.host().compare(apiBase_.host(), Qt::CaseInsensitive) == 0) {
        url.setScheme(QStringLiteral("https"));
        url.setPort(apiBase_.port());
    }
    return dispatch(buildRequest(url, auth), nullptr, auth);
}

QFuture<Result<Response>> ApiClient::send(const Endpoint& endpoint)
{
    if (apiBase_.isEmpty()) {
        return readyFuture<Response>(std::unexpected(
            ApiError::transport(QStringLiteral("no API base configured"))));
    }

    if (endpoint.auth == Endpoint::Auth::NextcloudLogin && !hasNextcloudLogin()) {
        return readyFuture<Response>(std::unexpected(ApiError::needsNextcloudLogin()));
    }

    Endpoint copy = endpoint;
    // 07 §5 — the idempotency key travels as a header, not a query item.
    // Endpoint carries it in the query so the factory stays a pure value.
    QString idempotencyKey;
    if (copy.query.hasQueryItem(QLatin1String(kIdempotencyMarker))) {
        idempotencyKey = copy.query.queryItemValue(QLatin1String(kIdempotencyMarker));
        copy.query.removeQueryItem(QLatin1String(kIdempotencyMarker));
    }

    QNetworkRequest request = buildRequest(copy.resolve(apiBase_), copy.auth, copy.password);
    if (copy.timeoutMs > 0) {
        request.setTransferTimeout(copy.timeoutMs);
    }
    if (!copy.contentType.isEmpty()) {
        request.setRawHeader("Content-Type", copy.contentType);
    }
    if (!idempotencyKey.isEmpty()) {
        request.setRawHeader("Idempotency-Key", idempotencyKey.toUtf8());
    }
    return dispatch(request, &copy, copy.auth);
}

namespace {

/// The longest a request waits for its turn. Whoever asked is showing a
/// spinner meanwhile; past this it hears that the server wants a break.
constexpr auto kLongestWait = std::chrono::seconds(10);

/// Retry-After is a number of seconds or a date (RFC 9110 §10.2.3).
std::chrono::seconds retryAfterFrom(const QByteArray& header, const QDateTime& now)
{
    if (header.isEmpty()) {
        return std::chrono::seconds(60);
    }
    bool isNumber = false;
    const int seconds = header.trimmed().toInt(&isNumber);
    if (isNumber) {
        return std::chrono::seconds(std::clamp(seconds, 1, 3600));
    }
    const QDateTime until = QDateTime::fromString(QString::fromLatin1(header.trimmed()),
                                                  Qt::RFC2822Date);
    return std::chrono::seconds(until.isValid()
                                    ? std::clamp<qint64>(now.secsTo(until), 1, 3600)
                                    : 60);
}

}  // namespace

QFuture<Result<Response>> ApiClient::dispatch(const QNetworkRequest& request,
                                              const Endpoint* endpoint, Endpoint::Auth auth)
{
    ensureManager();

    auto promise = std::make_shared<QPromise<Result<Response>>>();
    promise->start();
    QFuture<Result<Response>> future = promise->future();

    const QString host = request.url().host();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto delay = limiter_.delayFor(host, now);

    if (delay > kLongestWait) {
        // The server said to stay away for longer than anybody waits. Held
        // back, the request would leave whoever asked loading for minutes.
        ApiError error = ApiError::http(429);
        error.retryAfter = std::chrono::duration_cast<std::chrono::seconds>(delay);
        return readyFuture<Response>(std::unexpected(std::move(error)));
    }

    // The bucket is charged at scheduling time rather than at completion, so
    // a burst of parallel requests is counted as a burst.
    limiter_.recordRequest(host, now);

    const QByteArray method = endpoint != nullptr ? endpoint->methodName()
                                                  : QByteArrayLiteral("GET");
    const QByteArray body = endpoint != nullptr ? endpoint->body : QByteArray{};

    const bool withToken = auth == Endpoint::Auth::Token;
    auto fire = [this, promise, request, method, body, host, withToken] {
        QNetworkReply* reply = nullptr;
        if (method == "GET") {
            reply = nam_->get(request);
        } else if (method == "POST") {
            reply = nam_->post(request, body);
        } else if (method == "PUT") {
            reply = nam_->put(request, body);
        } else if (method == "DELETE") {
            reply = nam_->deleteResource(request);
        } else {
            reply = nam_->sendCustomRequest(request, method, body);
        }
        if (reply == nullptr) {
            promise->addResult(std::unexpected(
                ApiError::transport(QStringLiteral("request could not be created"))));
            promise->finish();
            return;
        }

        QObject::connect(reply, &QNetworkReply::finished, this,
                         [this, reply, promise, host, withToken] {
            reply->deleteLater();

            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray payload = reply->readAll();

            limiter_.applyHeaders(host, reply->rawHeader("X-RateLimit-Limit"),
                                  reply->rawHeader("X-RateLimit-Remaining"),
                                  reply->rawHeader("X-RateLimit-Reset"));

            // Nothing here calls abort(): a cancelled reply is one that ran
            // into the transfer timeout, possibly in the middle of its body.
            if (reply->error() == QNetworkReply::OperationCanceledError
                || reply->error() == QNetworkReply::TimeoutError) {
                promise->addResult(std::unexpected(
                    ApiError::transport(tr("The server did not answer in time."))));
                promise->finish();
                return;
            }

            if (status == 0) {
                promise->addResult(std::unexpected(
                    ApiError::transport(reply->errorString())));
                promise->finish();
                return;
            }

            if (status >= 200 && status < 300) {
                Response response;
                response.status = status;
                response.body   = payload;
                response.link   = LinkHeader::parse(reply->rawHeader("Link"));
                promise->addResult(std::move(response));
                promise->finish();
                return;
            }

            ApiError error = ApiError::http(status, errorBodyMessage(payload));
            error.heldForReview = status == 422
                && QJsonDocument::fromJson(payload).object().value(u"held_for_review").toBool();
            error.code = QJsonDocument::fromJson(payload).object().value(u"code").toString();
            if (status == 429) {
                const QDateTime answered = QDateTime::currentDateTimeUtc();
                const auto seconds = retryAfterFrom(reply->rawHeader("Retry-After"), answered);
                error.retryAfter = seconds;
                limiter_.applyRetryAfter(host, seconds, answered);
            }
            if (withToken && error.requiresReauthentication() && !authFailureReported_) {
                authFailureReported_ = true;
                Q_EMIT authenticationFailed();
            }
            if (error.suggestsReprobe()) {
                Q_EMIT reprobeSuggested();
            }
            promise->addResult(std::unexpected(std::move(error)));
            promise->finish();
        });
    };

    if (delay.count() > 0) {
        QTimer::singleShot(static_cast<int>(delay.count()), this, fire);
    } else {
        fire();
    }
    return future;
}

// ---- Typed helpers --------------------------------------------------------

namespace {

Result<Paginated<models::Status>> decodeStatuses(const Result<Response>& r)
{
    if (!r) {
        return std::unexpected(r.error());
    }
    const QJsonDocument doc = r->json();
    if (!doc.isArray()) {
        return std::unexpected(
            ApiError::decode(QStringLiteral("expected a JSON array")));
    }
    Paginated<models::Status> page;
    // 04 §2 rule 1 — a malformed entity must never fail its page.
    page.items = models::lossyArray<models::Status>(doc.array(),
                                                    &page.decodeFailures);
    page.next = r->link.next;
    page.prev = r->link.prev;
    return page;
}

}  // namespace

QFuture<Result<Paginated<models::Status>>> ApiClient::statuses(const Endpoint& e)
{
    return send(e).then(this, decodeStatuses);
}

QFuture<Result<Paginated<models::Status>>> ApiClient::statuses(const QUrl& absolute,
                                                                        Endpoint::Auth auth)
{
    return get(absolute, auth).then(this, decodeStatuses);
}

QFuture<Result<models::Status>> ApiClient::status(const Endpoint& e)
{
    return send(e).then(this, [](const Result<Response>& r) -> Result<models::Status> {
        if (!r) {
            return std::unexpected(r.error());
        }
        auto decoded = models::Status::fromJson(r->object());
        if (!decoded) {
            return std::unexpected(ApiError::decode(decoded.error().toString()));
        }
        return std::move(decoded.value());
    });
}

QFuture<Result<models::Account>> ApiClient::account(const Endpoint& e)
{
    return send(e).then(this, [](const Result<Response>& r) -> Result<models::Account> {
        if (!r) {
            return std::unexpected(r.error());
        }
        auto decoded = models::Account::fromJson(r->object());
        if (!decoded) {
            return std::unexpected(ApiError::decode(decoded.error().toString()));
        }
        return std::move(decoded.value());
    });
}

QFuture<Result<models::Instance>> ApiClient::instance()
{
    // 02 §3 — v2 first, falling back to v1 on any failure. The fallback is
    // chained rather than awaited: calling QFuture::result() inside a
    // continuation blocks the thread that would have to run the inner
    // request, which deadlocks instead of falling back.
    auto promise = std::make_shared<QPromise<Result<models::Instance>>>();
    promise->start();
    QFuture<Result<models::Instance>> future = promise->future();

    send(Endpoint::instance::v2()).then(this, [this, promise](const Result<Response>& r) {
        if (r) {
            if (auto decoded = models::Instance::fromJsonV2(r->object())) {
                promise->addResult(std::move(decoded.value()));
                promise->finish();
                return;
            }
        }
        send(Endpoint::instance::v1())
            .then(this, [promise](const Result<Response>& v1) {
                if (!v1) {
                    promise->addResult(std::unexpected(v1.error()));
                    promise->finish();
                    return;
                }
                auto decoded = models::Instance::fromJsonV1(v1->object());
                if (!decoded) {
                    promise->addResult(std::unexpected(
                        ApiError::decode(decoded.error().toString())));
                } else {
                    promise->addResult(std::move(decoded.value()));
                }
                promise->finish();
            });
    });
    return future;
}

}  // namespace aloha::network
