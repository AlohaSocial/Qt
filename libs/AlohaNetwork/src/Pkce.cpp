// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/Pkce.h"

#include <QCryptographicHash>
#include <QRandomGenerator>

namespace aloha::network {

QByteArray Pkce::base64UrlEncode(QByteArrayView in)
{
    return QByteArray(in.data(), in.size())
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

namespace {

QString randomBase64Url(int bytes)
{
    QByteArray raw(bytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(
        reinterpret_cast<quint32*>(raw.data()),
        reinterpret_cast<quint32*>(raw.data() + raw.size()));
    return QString::fromLatin1(Pkce::base64UrlEncode(raw));
}

}  // namespace

QString Pkce::challengeFor(const QString& verifier)
{
    // The hash is over the verifier's ASCII bytes, not over decoded base64.
    const QByteArray digest =
        QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256);
    return QString::fromLatin1(base64UrlEncode(digest));
}

Pkce Pkce::generate()
{
    Pkce p;
    p.verifier  = randomBase64Url(64);
    p.challenge = challengeFor(p.verifier);
    return p;
}

QString Pkce::generateState()
{
    return randomBase64Url(32);
}

bool Pkce::constantTimeEquals(const QString& a, const QString& b)
{
    const QByteArray x = a.toUtf8();
    const QByteArray y = b.toUtf8();
    // Comparing lengths early leaks only the length, which is not secret.
    if (x.size() != y.size()) {
        return false;
    }
    quint8 diff = 0;
    for (qsizetype i = 0; i < x.size(); ++i) {
        diff |= static_cast<quint8>(x[i]) ^ static_cast<quint8>(y[i]);
    }
    return diff == 0;
}

}  // namespace aloha::network
