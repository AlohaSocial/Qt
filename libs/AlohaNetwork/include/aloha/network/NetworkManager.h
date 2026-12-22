// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The one way the app makes a QNetworkAccessManager. Every request carries
// its own credentials (a bearer token or an app password), so cookies have
// nothing to do here, and they do harm: Nextcloud answers a login with a
// session cookie, and on a manager shared by two accounts of one server that
// session wins over the other account's password — B's request acts as A.

#include <QNetworkCookie>
#include <QNetworkCookieJar>

class QNetworkAccessManager;
class QUrl;

namespace aloha::network {

/// Keeps nothing and sends nothing.
class NoCookieJar final : public QNetworkCookieJar {
    Q_OBJECT
public:
    using QNetworkCookieJar::QNetworkCookieJar;
    [[nodiscard]] QList<QNetworkCookie> cookiesForUrl(const QUrl&) const override { return {}; }
    bool setCookiesFromUrl(const QList<QNetworkCookie>&, const QUrl&) override { return false; }
};

/// How long a request may go without a byte in either direction before it is
/// given up: without a limit, one connection lost to a sleeping laptop left
/// its feed waiting for good.
inline constexpr int kTransferTimeoutMs = 45'000;
/// An upload ends with the server working on the file, saying nothing.
inline constexpr int kUploadTimeoutMs = 300'000;

[[nodiscard]] QNetworkAccessManager* makeNetworkManager(QObject* parent = nullptr);

/// Same scheme, host and port.
[[nodiscard]] bool isSameOrigin(const QUrl& a, const QUrl& b);

}  // namespace aloha::network
