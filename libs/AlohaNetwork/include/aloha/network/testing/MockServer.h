// SPDX-License-Identifier: MIT
#pragma once

// 12 §2 — a QNetworkAccessManager subclass overriding createRequest, the
// direct analogue of the Apple app's URLProtocol subclass. Every
// configuration must produce a working app in the integration tests, and the
// no-rewrite one is still the most important test in the suite.

#include <QNetworkAccessManager>
#include <QStringList>
#include <QUrl>

#include <optional>
#include <utility>

namespace aloha::network::testing {

class MockServer : public QNetworkAccessManager {
    Q_OBJECT

public:
    enum class Flavour {
        /// Nextcloud Social with the PR #2250 rewrite rules: API at the root.
        NextcloudRewritten,
        /// Nextcloud Social without them: API only under
        /// /index.php/apps/social/. The most important configuration.
        NextcloudNoRewrite,
        Mastodon43,
        /// Serves the Mastodon surface and 404s every extension route.
        NoExtensions,
        RateLimited,
        MalformedEntities,
        /// Advertises a streaming URL and serves /health.
        StreamingWorking,
        /// Advertises a streaming URL whose proxy refuses the upgrade — the
        /// common self-hosted misconfiguration 02 §3's health probe exists
        /// for.
        StreamingBroken,
    };

    explicit MockServer(Flavour, QObject* parent = nullptr);

    [[nodiscard]] Flavour flavour() const { return flavour_; }
    [[nodiscard]] QString host() const { return host_; }
    /// The base a correct probe should settle on for this flavour.
    [[nodiscard]] QUrl expectedApiBase() const;

    /// Every absolute URL the mock was asked for, in order. Lets a test
    /// assert that no request reached an origin host — 06 §3.
    [[nodiscard]] QStringList requestLog() const { return requestLog_; }
    void clearLog() { requestLog_.clear(); requests_.clear(); }

    /// One request as the server saw it: what a test asserts on when the
    /// route alone is not the whole story — a form body, a bearer token.
    struct LoggedRequest {
        QByteArray method;
        QUrl url;
        QByteArray body;
        QByteArray authorization;
        QByteArray idempotencyKey;
    };
    [[nodiscard]] QList<LoggedRequest> requests() const { return requests_; }
    /// The requests whose method matches and whose path ends with `suffix`.
    [[nodiscard]] QList<LoggedRequest> requestsTo(const QByteArray& method,
                                                  const QString& suffix) const;

    /// Every request that carries a bearer token is refused with 401, as a
    /// server does once a token has been revoked or has expired — 03 §5.
    void setRejectTokens(bool reject) { rejectTokens_ = reject; }
    /// Status actions (favourite, boost, bookmark, pin, mute and their undos,
    /// delete, block, mute an account) and the edit history answer 500, so a
    /// test can see an optimistic change being put back or a failure said.
    void setFailStatusActions(bool fail) { failStatusActions_ = fail; }
    /// POST /api/v1/statuses answers 422, as a server refusing a post does.
    void setFailPosting(bool fail) { failPosting_ = fail; }

    /// Number of statuses a timeline page returns. Used to exercise the
    /// short-page and gap rules.
    void setPageSize(int n) { pageSize_ = n; }

    /// `configuration.wellbeing.break_reminder_minutes` in both instance
    /// documents. The Nextcloud flavours publish the server's default of 30
    /// unless told otherwise; the others publish nothing, as Mastodon does.
    /// std::nullopt removes the key.
    void setBreakReminderMinutes(std::optional<int> minutes)
    {
        breakReminderMinutes_ = minutes;
        breakReminderSet_ = true;
    }

protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest&,
                                 QIODevice* outgoing) override;

private:
    struct Route {
        int status = 200;
        QByteArray body;
        QByteArray link;
        QByteArray contentType = "application/json";

        // Constructors rather than aggregate initialisation: almost every
        // route names two of the four fields, and -Wmissing-field-initializers
        // is an error in CI.
        Route() = default;
        Route(int httpStatus, QByteArray payload)
            : status(httpStatus), body(std::move(payload)) {}
        Route(int httpStatus, QByteArray payload, QByteArray linkHeader)
            : status(httpStatus), body(std::move(payload)),
              link(std::move(linkHeader)) {}
        Route(int httpStatus, QByteArray payload, QByteArray linkHeader,
              QByteArray type)
            : status(httpStatus), body(std::move(payload)),
              link(std::move(linkHeader)), contentType(std::move(type)) {}
    };

    [[nodiscard]] Route resolve(const QString& path, const QUrlQuery&,
                                Operation, const QByteArray& body = {}) const;
    [[nodiscard]] bool pathIsUnderApiBase(QString& path) const;
    /// `idOffset` keeps the lists apart: Home's posts are 1…n, a bookmark
    /// page's 201…, a video page's 501…, so a test can tell which list an
    /// action came from by the id it reached.
    [[nodiscard]] QByteArray timelinePage(const QUrlQuery&, int idOffset = 0) const;
    [[nodiscard]] Route searchResults(const QUrlQuery&) const;
    [[nodiscard]] Route statusRoute(const QString& path, Operation) const;
    [[nodiscard]] Route createStatus(const QByteArray& body) const;
    [[nodiscard]] std::optional<int> breakReminderMinutes() const;

    Flavour flavour_;
    QString host_ = QStringLiteral("cloud.example");
    QStringList requestLog_;
    QList<LoggedRequest> requests_;
    bool rejectTokens_ = false;
    bool failStatusActions_ = false;
    bool failPosting_ = false;
    int pageSize_ = 20;
    std::optional<int> breakReminderMinutes_;
    bool breakReminderSet_ = false;
    mutable int requestCount_ = 0;
};

}  // namespace aloha::network::testing
