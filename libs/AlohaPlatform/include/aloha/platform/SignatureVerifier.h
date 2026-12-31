// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 11 §3 — checks an Ed25519 signature (RFC 8032), for the signed lists of the
// Aloha Directory. An interface, so that what does the arithmetic is a
// library's code and never this app's.
//
// No library this app links has Ed25519 on every system it runs on, so
// system() answers with nothing: whoever needs a signature checked has to
// treat what it signs as unusable (14 §3 item 11).

#include <QByteArray>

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

    /// This build's verifier, or null where it has none.
    [[nodiscard]] static const SignatureVerifier* system();
};

}  // namespace aloha::platform
