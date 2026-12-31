// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/SignedList.h"

#include "aloha/platform/SignatureVerifier.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <optional>

namespace aloha::network {
namespace {

using platform::SignatureVerifier;

constexpr qsizetype kMostSignatures = 8;
constexpr qint64 kClockSkewSeconds = 300;

std::optional<QByteArray> fromBase64Url(const QString& text)
{
    const QByteArray encoded = text.toUtf8();
    if (encoded.contains('=')) {
        return std::nullopt;
    }
    const auto decoded = QByteArray::fromBase64Encoding(
        encoded, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded) {
        return std::nullopt;
    }
    return *decoded;
}

QDateTime dateOf(const QJsonValue& value)
{
    return QDateTime::fromString(value.toString(), Qt::ISODate).toUTC();
}

bool signedByOneOf(const QByteArray& bytes, const QJsonArray& signatures, const ListKeys& trusted,
                   const SignatureVerifier& verifier)
{
    return std::ranges::any_of(signatures, [&](const QJsonValue& value) {
        const QJsonObject entry = value.toObject();
        // An unknown or revoked key is passed over: during a rotation the
        // other signature is the one that counts.
        const auto key = trusted.constFind(entry.value(u"kid").toString());
        if (key == trusted.constEnd() || entry.value(u"alg").toString() != QLatin1String("Ed25519")) {
            return false;
        }
        const auto signature = fromBase64Url(entry.value(u"sig").toString());
        return signature && signature->size() == SignatureVerifier::kSignatureBytes
            && verifier.verify(bytes, *signature, *key);
    });
}

}  // namespace

QByteArray decodePublicKey(const QString& text)
{
    const auto key = fromBase64Url(text);
    return key && key->size() == SignatureVerifier::kPublicKeyBytes ? *key : QByteArray();
}

std::expected<SignedList, ListProblem> openSignedList(const QByteArray& envelope, const QString& name,
                                                      const ListKeys& trusted,
                                                      const SignatureVerifier& verifier,
                                                      const QDateTime& now)
{
    if (envelope.size() > kLargestList) {
        return std::unexpected(ListProblem::Format);
    }
    const QJsonObject outer = QJsonDocument::fromJson(envelope).object();
    const QJsonArray signatures = outer.value(u"signatures").toArray();
    const auto bytes = fromBase64Url(outer.value(u"payload").toString());
    if (!bytes || bytes->isEmpty() || signatures.isEmpty() || signatures.size() > kMostSignatures) {
        return std::unexpected(ListProblem::Format);
    }
    if (!signedByOneOf(*bytes, signatures, trusted, verifier)) {
        return std::unexpected(ListProblem::Signature);
    }

    SignedList list;
    list.bytes = *bytes;
    list.payload = QJsonDocument::fromJson(*bytes).object();
    list.serial = list.payload.value(u"serial").toInteger();
    list.issuedAt = dateOf(list.payload.value(u"issued_at"));
    list.expiresAt = dateOf(list.payload.value(u"expires_at"));
    if (list.payload.value(u"list").toString() != name || list.payload.value(u"version").toInteger() != 1
        || list.serial < 1 || !list.issuedAt.isValid() || !list.expiresAt.isValid()) {
        return std::unexpected(ListProblem::Format);
    }
    if (list.issuedAt > now.addSecs(kClockSkewSeconds)) {
        return std::unexpected(ListProblem::Clock);
    }
    return list;
}

bool mayReplace(const SignedList& kept, const SignedList& candidate)
{
    return candidate.serial > kept.serial || candidate.bytes == kept.bytes;
}

ListKeys activeListKeys(const SignedList& keySet, const QDateTime& now)
{
    ListKeys keys;
    const QJsonArray entries = keySet.payload.value(u"keys").toArray();
    for (const QJsonValue& value : entries) {
        const QJsonObject entry = value.toObject();
        if (entry.value(u"alg").toString() != QLatin1String("Ed25519")
            || entry.value(u"status").toString() != QLatin1String("active")) {
            continue;
        }
        const QJsonValue until = entry.value(u"not_after");
        if (!until.isUndefined() && !until.isNull()) {
            // A date that cannot be read is not provably in the future.
            const QDateTime last = dateOf(until);
            if (!last.isValid() || last < now) {
                continue;
            }
        }
        const QString kid = entry.value(u"kid").toString();
        const QByteArray key = decodePublicKey(entry.value(u"public_key").toString());
        if (kid.isEmpty() || key.isEmpty()) {
            return {};
        }
        keys.insert(kid, key);
    }
    return keys;
}

}  // namespace aloha::network
