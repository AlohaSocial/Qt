// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §3 — a per-host token bucket shared across accounts, so five accounts on
// one small instance behave like one. Reads X-RateLimit-* where present.

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QString>

#include <chrono>
#include <optional>

namespace aloha::network {

class RateLimiter {
public:
    /// Default budget for a host that publishes no limit: generous enough
    /// never to bite a person using the app, tight enough that a runaway
    /// loop is throttled rather than hammering somebody's Raspberry Pi.
    static constexpr int kDefaultBurst = 40;
    static constexpr double kDefaultRefillPerSecond = 2.0;

    /// Time to wait before this host will accept another request.
    [[nodiscard]] std::chrono::milliseconds delayFor(const QString& host,
                                                     const QDateTime& now);
    void recordRequest(const QString& host, const QDateTime& now);
    /// Adopts the server's own numbers when it publishes them.
    void applyHeaders(const QString& host, const QByteArray& limit,
                      const QByteArray& remaining, const QByteArray& reset);
    /// 02 §5 — on 429, honour Retry-After; absent it, back off. Either way
    /// the frequency is halved for an hour, and is the usual one after it.
    void applyRetryAfter(const QString& host, std::chrono::seconds,
                         const QDateTime& now);

    void reset();

private:
    struct Bucket {
        double tokens = kDefaultBurst;
        double refillPerSecond = kDefaultRefillPerSecond;
        double capacity = kDefaultBurst;
        QDateTime lastRefill;
        QDateTime blockedUntil;
        /// Until then only half as many requests are sent.
        QDateTime slowedUntil;

        [[nodiscard]] double refillAt(const QDateTime& now) const;
    };
    Bucket& bucketFor(const QString& host, const QDateTime& now);

    QHash<QString, Bucket> buckets_;
};

}  // namespace aloha::network
