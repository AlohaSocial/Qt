// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/SignatureVerifier.h"

#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>

#include <memory>

namespace aloha::platform {

namespace {

struct Free {
    void operator()(EVP_PKEY* key) const { EVP_PKEY_free(key); }
    void operator()(EVP_MD_CTX* context) const { EVP_MD_CTX_free(context); }
};

/// Takes back what OpenSSL notes about a failure. Qt's TLS may use the same
/// library on this thread, and would read it as an error of its own.
class NoTrace {
public:
    NoTrace() { ERR_set_mark(); }
    ~NoTrace() { ERR_pop_to_mark(); }
    Q_DISABLE_COPY_MOVE(NoTrace)
};

const unsigned char* bytes(const QByteArray& data)
{
    return reinterpret_cast<const unsigned char*>(data.constData());
}

class OpenSslVerifier final : public SignatureVerifier {
public:
    [[nodiscard]] bool verify(const QByteArray& message, const QByteArray& signature,
                              const QByteArray& publicKey) const override
    {
        if (publicKey.size() != kPublicKeyBytes || signature.size() != kSignatureBytes) {
            return false;
        }
        const NoTrace noTrace;
        const std::unique_ptr<EVP_PKEY, Free> key(
            EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, bytes(publicKey), kPublicKeyBytes));
        const std::unique_ptr<EVP_MD_CTX, Free> context(EVP_MD_CTX_new());
        // Ed25519 hashes by itself, so there is no digest to name. 1 is the
        // only answer that means valid; there are several for "no".
        return key && context
            && EVP_DigestVerifyInit(context.get(), nullptr, nullptr, nullptr, key.get()) == 1
            && EVP_DigestVerify(context.get(), bytes(signature), kSignatureBytes, bytes(message),
                                static_cast<size_t>(message.size())) == 1;
    }
};

}  // namespace

const SignatureVerifier* SignatureVerifier::system()
{
    static const OpenSslVerifier verifier;
    return &verifier;
}

QString SignatureVerifier::libraryVersion()
{
    return QString::fromLatin1(OpenSSL_version(OPENSSL_VERSION_STRING));
}

}  // namespace aloha::platform
