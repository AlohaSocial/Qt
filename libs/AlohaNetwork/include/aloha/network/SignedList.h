// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §10 — the envelope of the Aloha Directory's lists, as its docs/lists.md
// has every client check it. A list is worth something only for its
// signature: the bytes are checked first and read as JSON second, and it does
// not matter where they came from.
//
//   keys.json     signed by a root key pinned in the app; names the list keys
//   servers.json  signed by one of those list keys

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QString>

#include <expected>

namespace aloha::platform {
class SignatureVerifier;
}

namespace aloha::network {

/// kid → the raw 32 bytes of an Ed25519 public key.
using ListKeys = QHash<QString, QByteArray>;

enum class ListProblem {
    Format,      ///< not an envelope, too large, or not the list asked for
    Signature,   ///< no valid signature by a trusted key
    Clock,       ///< issued in the future
    Replay,      ///< an older list than the one kept
};

struct SignedList {
    /// The exact bytes that were signed, and what they say.
    QByteArray bytes;
    QJsonObject payload;
    qint64 serial = 0;
    QDateTime issuedAt;
    QDateTime expiresAt;

    [[nodiscard]] bool expired(const QDateTime& now) const { return expiresAt < now; }
    /// After 90 days without a newer list nobody is sent to a server by it.
    [[nodiscard]] bool tooOld(const QDateTime& now) const { return issuedAt.addDays(90) < now; }
};

/// The largest envelope read; a larger one is refused unread.
inline constexpr qint64 kLargestList = 8'000'000;

/// Checks everything but the serial. `name` is what the payload's "list" has
/// to say.
[[nodiscard]] std::expected<SignedList, ListProblem>
openSignedList(const QByteArray& envelope, const QString& name, const ListKeys& trusted,
               const platform::SignatureVerifier&, const QDateTime& now);

/// Whether `candidate` may take the place of `kept`: a higher serial, or the
/// very same list, signed anew while a key is replaced.
[[nodiscard]] bool mayReplace(const SignedList& kept, const SignedList& candidate);

/// The list keys a key set trusts at `now`: active, and before their
/// `not_after` where they have one. Empty when it trusts none, or when one of
/// its entries cannot be read.
[[nodiscard]] ListKeys activeListKeys(const SignedList& keySet, const QDateTime& now);

/// A public key as the lists write it: base64url of 32 bytes. Empty for
/// anything else.
[[nodiscard]] QByteArray decodePublicKey(const QString& text);

}  // namespace aloha::network
