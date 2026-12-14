// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §2 — API base discovery. Mastodon's client protocol has no way to be
// told about a non-root API base, and Nextcloud Social's routes live under
// the app prefix unless an administrator applied the rewrite rules. This is
// the single most important thing to get right: it is the difference between
// "works with my Nextcloud" and "doesn't".

#include "aloha/network/ApiClient.h"

#include <QFuture>
#include <QObject>

namespace aloha::network {

class ServerProbe : public QObject {
    Q_OBJECT

public:
    struct Outcome {
        QUrl apiBase;
        models::Instance instance;
        models::ServerCapabilities capabilities;
        /// Every base tried, in order, so the failure UI can say what it did
        /// in plain language rather than showing a status code.
        QStringList attempted;
    };

    static constexpr int kPerCandidateTimeoutMs = 5000;
    static constexpr int kTotalBudgetMs = 10000;

    explicit ServerProbe(QNetworkAccessManager*, QObject* parent = nullptr);

    /// Strips a leading @handle@, trims, lowercases the host, defaults the
    /// scheme to https, and keeps any typed path as a hint.
    [[nodiscard]] static QString normaliseInput(const QString& typed);
    /// The six candidates of 03 §2, in the order they are tried. The lowest
    /// numbered success wins, which is why they are returned ordered rather
    /// than as a set.
    [[nodiscard]] static QList<QUrl> candidatesFor(const QString& typed);

    [[nodiscard]] QFuture<Result<Outcome>> discover(const QString& typed);

    /// Runs against an already-known base, on launch and every 24 h.
    [[nodiscard]] QFuture<Result<models::ServerCapabilities>>
    detectCapabilities(const QUrl& apiBase, const models::Instance&);

private:
    QNetworkAccessManager* nam_ = nullptr;
};

}  // namespace aloha::network
