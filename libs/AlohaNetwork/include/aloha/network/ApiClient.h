// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 01 §3 — one client per account. Every call returns a QFuture carrying a
// Result, so a caller composes with .then() and never nests callbacks.
//
// The spec names QCoro for this. It is not vendored here: QFuture
// continuations cover the same ground with no dependency, at some cost in
// legibility. See 14 §6.

#include "aloha/network/ApiError.h"
#include "aloha/network/Endpoint.h"
#include "aloha/network/LinkHeader.h"
#include "aloha/network/RateLimiter.h"

#include "aloha/models/Instance.h"
#include "aloha/models/Notification.h"
#include "aloha/models/ServerCapabilities.h"
#include "aloha/models/Status.h"

#include <QFuture>
#include <QJsonDocument>
#include <QObject>

#include <QNetworkRequest>

class QNetworkAccessManager;
class QNetworkReply;

namespace aloha::network {

struct Response {
    int        status = 0;
    QByteArray body;
    LinkHeader link;

    [[nodiscard]] QJsonDocument json() const;
    [[nodiscard]] QJsonObject object() const;
    [[nodiscard]] QJsonArray  array() const;
};

class ApiClient : public QObject {
    Q_OBJECT

public:
    /// The budget every request of this client is counted against.
    [[nodiscard]] RateLimiter& rateLimiter() { return limiter_; }

    explicit ApiClient(QObject* parent = nullptr);
    ~ApiClient() override;

    void setApiBase(const QUrl&);
    [[nodiscard]] QUrl apiBase() const { return apiBase_; }
    void setAccessToken(const QString&);
    [[nodiscard]] bool hasToken() const { return !token_.isEmpty(); }
    /// MediaUploader builds its own QNetworkRequest — a multipart body cannot
    /// travel in an Endpoint — so it needs the bearer this client holds.
    [[nodiscard]] QString accessToken() const { return token_; }

    /// The Nextcloud login of this same account, for the routes that take
    /// nothing else (Endpoint::Auth::NextcloudLogin). Empty to forget it.
    void setNextcloudLogin(const QString& user, const QString& appPassword);
    [[nodiscard]] bool hasNextcloudLogin() const { return !nextcloudPassword_.isEmpty(); }

    /// Tests and the mock server inject their own manager. Ownership stays
    /// with the caller.
    void setNetworkAccessManager(QNetworkAccessManager*);
    [[nodiscard]] QNetworkAccessManager* networkAccessManager();

    /// Absolute-URL send, for following a Link header cursor — 02 §4 requires
    /// following the URL rather than rebuilding it.
    [[nodiscard]] QFuture<Result<Response>> get(const QUrl& absolute,
                                                Endpoint::Auth = Endpoint::Auth::Token);
    [[nodiscard]] QFuture<Result<Response>> send(const Endpoint&);

    // -- Typed helpers -------------------------------------------------------
    [[nodiscard]] QFuture<Result<Paginated<models::Status>>> statuses(const Endpoint&);
    [[nodiscard]] QFuture<Result<Paginated<models::Status>>> statuses(
        const QUrl& absolute, Endpoint::Auth = Endpoint::Auth::Token);
    [[nodiscard]] QFuture<Result<models::Status>>   status(const Endpoint&);
    [[nodiscard]] QFuture<Result<models::Account>>  account(const Endpoint&);
    [[nodiscard]] QFuture<Result<models::Instance>> instance();

Q_SIGNALS:
    /// A different server or Social OAuth bearer invalidates viewer-specific state.
    void accountContextChanged();
    /// 03 §5 — a 401 marks the account, pauses its sync and its send queue,
    /// and prompts. Emitted once per transition, not per request.
    void authenticationFailed();
    /// 03 §2 — a 404 on a route that should exist may mean an administrator
    /// added or removed the rewrite rules.
    void reprobeSuggested();

private:
    [[nodiscard]] QFuture<Result<Response>> dispatch(const QNetworkRequest&, const Endpoint*,
                                                     Endpoint::Auth);
    [[nodiscard]] QNetworkRequest buildRequest(const QUrl&, Endpoint::Auth,
                                               const QString& password = {}) const;
    void ensureManager();

    QNetworkAccessManager* nam_ = nullptr;
    bool ownsManager_ = false;
    QUrl    apiBase_;
    QString token_;
    QString nextcloudUser_;
    QString nextcloudPassword_;
    RateLimiter limiter_;
    bool authFailureReported_ = false;
};

}  // namespace aloha::network
