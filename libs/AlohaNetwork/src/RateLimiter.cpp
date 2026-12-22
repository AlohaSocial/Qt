// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/RateLimiter.h"

namespace aloha::network {

double RateLimiter::Bucket::refillAt(const QDateTime& now) const
{
    const bool slowed = slowedUntil.isValid() && slowedUntil > now;
    return slowed ? std::max(0.05, refillPerSecond / 2.0) : refillPerSecond;
}

RateLimiter::Bucket& RateLimiter::bucketFor(const QString& host, const QDateTime& now)
{
    auto it = buckets_.find(host);
    if (it == buckets_.end()) {
        Bucket fresh;
        fresh.lastRefill = now;
        it = buckets_.insert(host, fresh);
    }
    Bucket& b = it.value();
    if (b.lastRefill.isValid()) {
        const double elapsed = b.lastRefill.msecsTo(now) / 1000.0;
        if (elapsed > 0.0) {
            b.tokens = std::min(b.capacity, b.tokens + elapsed * b.refillAt(now));
            b.lastRefill = now;
        }
    } else {
        b.lastRefill = now;
    }
    return b;
}

std::chrono::milliseconds RateLimiter::delayFor(const QString& host,
                                                const QDateTime& now)
{
    Bucket& b = bucketFor(host, now);
    if (b.blockedUntil.isValid() && b.blockedUntil > now) {
        return std::chrono::milliseconds(now.msecsTo(b.blockedUntil));
    }
    if (b.tokens >= 1.0) {
        return std::chrono::milliseconds(0);
    }
    const double needed = 1.0 - b.tokens;
    return std::chrono::milliseconds(
        static_cast<qint64>((needed / b.refillAt(now)) * 1000.0));
}

void RateLimiter::recordRequest(const QString& host, const QDateTime& now)
{
    Bucket& b = bucketFor(host, now);
    b.tokens = std::max(0.0, b.tokens - 1.0);
}

void RateLimiter::applyHeaders(const QString& host, const QByteArray& limit,
                               const QByteArray& remaining, const QByteArray& reset)
{
    if (limit.isEmpty() && remaining.isEmpty()) {
        return;
    }
    Bucket& b = bucketFor(host, QDateTime::currentDateTimeUtc());
    bool ok = false;
    if (const int total = limit.toInt(&ok); ok && total > 0) {
        b.capacity = total;
    }
    if (const int left = remaining.toInt(&ok); ok) {
        b.tokens = std::min(b.capacity, static_cast<double>(left));
    }
    if (!reset.isEmpty()) {
        const QDateTime resetAt =
            QDateTime::fromString(QString::fromUtf8(reset), Qt::ISODate);
        if (resetAt.isValid()) {
            const double seconds =
                std::max(1.0, QDateTime::currentDateTimeUtc().secsTo(resetAt)
                                  * 1.0);
            b.refillPerSecond = std::max(0.1, b.capacity / seconds);
        }
    }
}

void RateLimiter::applyRetryAfter(const QString& host, std::chrono::seconds after,
                                  const QDateTime& now)
{
    Bucket& b = bucketFor(host, now);
    b.blockedUntil = now.addSecs(after.count());
    b.tokens = 0.0;
    // Halve the frequency for an hour, as 02 §5 requires.
    b.slowedUntil = now.addSecs(3600);
}

void RateLimiter::reset()
{
    buckets_.clear();
}

}  // namespace aloha::network
