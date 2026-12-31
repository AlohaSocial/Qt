// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 11 §3 — checks an Ed25519 signature (RFC 8032), for the signed lists of the
// Aloha Directory. An interface, so that what does the arithmetic is a
// library's code and never this app's, and so that only one file knows which
// library that is: OpenSSL (01 §1).

#include <QByteArray>
#include <QString>

namespace aloha::platform {

class SignatureVerifier {
public:
    static constexpr qsizetype kPublicKeyBytes = 32;
    static constexpr qsizetype kSignatureBytes = 64;

    virtual ~SignatureVerifier() = default;

    /// Whether `signature` (64 bytes) is the one the holder of `publicKey`
    /// (32 bytes) made for exactly these bytes. False for anything else,
    /// wrong lengths included.
    [[nodiscard]] virtual bool verify(const QByteArray& message, const QByteArray& signature,
                                      const QByteArray& publicKey) const = 0;

    /// The app's verifier, never null. It can be used from any thread.
    [[nodiscard]] static const SignatureVerifier* system();
    /// The version of the library behind it that is loaded, for the notices.
    [[nodiscard]] static QString libraryVersion();
};

}  // namespace aloha::platform
