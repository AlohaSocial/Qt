// SPDX-License-Identifier: MIT
#pragma once

// 12 §2 — a QNetworkAccessManager subclass overriding createRequest, the
// direct analogue of the Apple app's URLProtocol subclass. Every
// configuration must produce a working app in the integration tests, and the
// no-rewrite one is still the most important test in the suite.

#include <QNetworkAccessManager>
#include <QStringList>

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
    void clearLog() { requestLog_.clear(); }

    /// Number of statuses a timeline page returns. Used to exercise the
    /// short-page and gap rules.
    void setPageSize(int n) { pageSize_ = n; }

    // -- Wellbeing: the per-user break reminder. 02 §8. ----------------------
    /// The signed-in user's stored value on the Nextcloud flavours, which
    /// serve it in /api/v1/preferences and on /api/v1/social/break_reminder.
    /// The other flavours serve neither, as Mastodon does. Default 30.
    void setBreakReminderMinutes(int minutes) { breakReminderMinutes_ = minutes; }
    [[nodiscard]] int breakReminderMinutes() const { return breakReminderMinutes_; }
    /// Every write to the route answers 500, so a client's revert path runs.
    void setRefuseBreakReminderWrites(bool refuse) { refuseBreakReminderWrites_ = refuse; }
    /// The verb and body of the most recent request, for asserting what a
    /// write actually sent.
    [[nodiscard]] QByteArray lastRequestMethod() const { return lastMethod_; }
    [[nodiscard]] QByteArray lastRequestBody() const { return lastBody_; }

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
                                Operation) const;
    [[nodiscard]] bool pathIsUnderApiBase(QString& path) const;
    [[nodiscard]] QByteArray timelinePage(const QUrlQuery&) const;
    /// The break-reminder route and the preferences document. Not const:
    /// a PATCH changes what the next read answers.
    [[nodiscard]] std::optional<Route> wellbeingRoute(QString path, const QByteArray& method,
                                                      const QByteArray& body);

    Flavour flavour_;
    QString host_ = QStringLiteral("cloud.example");
    QStringList requestLog_;
    int pageSize_ = 20;
    int breakReminderMinutes_ = 30;
    bool refuseBreakReminderWrites_ = false;
    QByteArray lastMethod_;
    QByteArray lastBody_;
    mutable int requestCount_ = 0;
};

}  // namespace aloha::network::testing
