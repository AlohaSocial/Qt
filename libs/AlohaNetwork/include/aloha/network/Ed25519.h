// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// RFC 8032 — checks an Ed25519 signature. Qt has no such function, and a
// crypto library would be a dependency for this one use. Checking handles
// only public values, so nothing here has to run in constant time; there is
// deliberately no way to sign.

#include <QByteArrayView>

namespace aloha::network {

/// Whether `signature` (64 bytes) over `message` was made with the private
/// half of `publicKey` (32 bytes).
[[nodiscard]] bool verifyEd25519(QByteArrayView publicKey, QByteArrayView message,
                                 QByteArrayView signature);

}  // namespace aloha::network
