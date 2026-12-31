// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The signed lists in this folder, and a verifier for lists a test makes up,
// whose signatures come from sign(). Of the real ones it knows those Node.js
// found valid (verified-signatures.json), so the app's own verifier can be
// compared with somebody else's.

#include "aloha/network/SignedList.h"
#include "aloha/platform/SignatureVerifier.h"
#include "aloha/ui/ServerDirectory.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace aloha::testing {

inline QByteArray directoryFile(const QString& name)
{
    QFile file(QStringLiteral(ALOHA_DIRECTORY_FIXTURES "/") + name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

inline QByteArray base64Url(const QByteArray& bytes)
{
    return bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

class FixtureVerifier final : public platform::SignatureVerifier {
public:
    FixtureVerifier()
    {
        const QJsonArray known = QJsonDocument::fromJson(directoryFile(QStringLiteral("verified-signatures.json"))).array();
        for (const QJsonValue& value : known) {
            const QJsonObject o = value.toObject();
            known_.append(o.value(u"public_key").toString().toLatin1() + ' ' + o.value(u"sha256").toString().toLatin1()
                          + ' ' + o.value(u"sig").toString().toLatin1());
        }
    }
    /// Not a signature anybody else would take for one.
    static QByteArray sign(const QByteArray& message, const QByteArray& key)
    {
        return QCryptographicHash::hash(key + message, QCryptographicHash::Sha512);
    }
    [[nodiscard]] bool verify(const QByteArray& message, const QByteArray& signature,
                              const QByteArray& publicKey) const override
    {
        const QByteArray sum = QCryptographicHash::hash(message, QCryptographicHash::Sha256).toHex();
        return known_.contains(base64Url(publicKey) + ' ' + sum + ' ' + base64Url(signature))
            || signature == sign(message, publicKey);
    }

private:
    QByteArrayList known_;
};

/// A list a test makes up, signed with these keys (kid → key).
inline QByteArray signedList(const QJsonObject& payload, const network::ListKeys& keys)
{
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QJsonArray signatures;
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        signatures.append(QJsonObject{{QStringLiteral("kid"), it.key()}, {QStringLiteral("alg"), QStringLiteral("Ed25519")},
                                      {QStringLiteral("sig"), QString::fromLatin1(base64Url(FixtureVerifier::sign(bytes, it.value())))}});
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("payload"), QString::fromLatin1(base64Url(bytes))},
                                     {QStringLiteral("signatures"), signatures}}).toJson();
}

inline QByteArray testRootKey()
{
    return network::decodePublicKey(QStringLiteral("gTl3Dqh9F19Wo1Rmw0x-zMuNipG07jeiXfYPW4_Js5Q"));
}

/// The moment the test lists were made for.
inline QDateTime directoryTime()
{
    return QDateTime::fromString(QStringLiteral("2026-11-14T02:02:04Z"), Qt::ISODate);
}

/// Trusts the test root key, at `*now`. Both have to outlive its use.
inline ui::ServerDirectory::Trust testTrust(const platform::SignatureVerifier* verifier, const QDateTime* now)
{
    ui::ServerDirectory::Trust trust;
    trust.rootKeys.insert(QStringLiteral("test-root"), testRootKey());
    trust.verifier = verifier;
    trust.clock = [now] { return *now; };
    return trust;
}

}  // namespace aloha::testing
