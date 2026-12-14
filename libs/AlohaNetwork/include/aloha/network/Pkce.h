// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §4 — PKCE, RFC 7636. The verifier is 64 bytes from the system CSPRNG,
// base64url with no padding; the challenge is S256 over the verifier's ASCII
// bytes, likewise base64url with no padding.

#include <QByteArray>
#include <QString>

namespace aloha::network {

struct Pkce {
    QString verifier;
    QString challenge;
    QString method = QStringLiteral("S256");

    [[nodiscard]] static Pkce generate();
    [[nodiscard]] static QString challengeFor(const QString& verifier);
    /// 32 random bytes, base64url. Compared in constant time on return; a
    /// mismatch aborts without an exchange.
    [[nodiscard]] static QString generateState();
    [[nodiscard]] static bool constantTimeEquals(const QString& a, const QString& b);

    [[nodiscard]] static QByteArray base64UrlEncode(QByteArrayView);
};

}  // namespace aloha::network
