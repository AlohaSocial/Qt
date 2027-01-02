// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalCredentialStore.h"
#include "PortalRequest.h"

#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLockFile>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QTimer>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <memory>
#include <QSocketNotifier>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace aloha::platform {
namespace {
constexpr auto kInterface = "org.freedesktop.portal.Secret";
constexpr auto kMagic = "ALOHAVAULT1";
constexpr int kNonceSize = 12;
constexpr int kTagSize = 16;
constexpr int kMinimumSecretSize = 16;
constexpr int kMaxVaultSize = 4 * 1024 * 1024;
constexpr auto kVaultName = "credentials.vault";
constexpr auto kTokenName = "portal-token";
using Cipher = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
using Kdf = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;

void wipe(QByteArray& bytes)
{
    if (!bytes.isEmpty()) {
        OPENSSL_cleanse(bytes.data(), static_cast<size_t>(bytes.size()));
        bytes.clear();
    }
}

const unsigned char* data(const QByteArray& bytes)
{
    return reinterpret_cast<const unsigned char*>(bytes.constData());
}
unsigned char* writable(QByteArray& bytes)
{
    return reinterpret_cast<unsigned char*>(bytes.data());
}

QByteArray deriveKey(const QByteArray& secret)
{
    const QByteArray context = QByteArrayLiteral("com.nextcloud.AlohaSocial/credential-vault/v1");
    Kdf kdf(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr), EVP_PKEY_CTX_free);
    QByteArray key(32, Qt::Uninitialized);
    size_t size = static_cast<size_t>(key.size());
    if (!kdf || EVP_PKEY_derive_init(kdf.get()) != 1
        || EVP_PKEY_CTX_set_hkdf_md(kdf.get(), EVP_sha256()) != 1
        || EVP_PKEY_CTX_set1_hkdf_key(kdf.get(), data(secret), static_cast<int>(secret.size())) != 1
        || EVP_PKEY_CTX_add1_hkdf_info(kdf.get(), data(context), static_cast<int>(context.size())) != 1
        || EVP_PKEY_derive(kdf.get(), writable(key), &size) != 1 || size != 32) {
        wipe(key);
    }
    return key;
}

QByteArray encrypt(const QByteArray& key, const QByteArray& plain)
{
    const QByteArray magic(kMagic);
    QByteArray nonce(kNonceSize, Qt::Uninitialized), tag(kTagSize, Qt::Uninitialized);
    QByteArray encrypted(plain.size() + EVP_MAX_BLOCK_LENGTH, Qt::Uninitialized);
    Cipher cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int length = 0, end = 0, aad = 0;
    if (!cipher || RAND_bytes(writable(nonce), kNonceSize) != 1
        || EVP_EncryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, data(key), data(nonce)) != 1
        || EVP_EncryptUpdate(cipher.get(), nullptr, &aad, data(magic), static_cast<int>(magic.size())) != 1
        || EVP_EncryptUpdate(cipher.get(), writable(encrypted), &length, data(plain), static_cast<int>(plain.size())) != 1
        || EVP_EncryptFinal_ex(cipher.get(), writable(encrypted) + length, &end) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_GET_TAG, kTagSize, tag.data()) != 1) {
        return {};
    }
    encrypted.resize(length + end);
    return magic + nonce + tag + encrypted;
}

bool decrypt(const QByteArray& key, const QByteArray& packet, QByteArray& plain)
{
    const QByteArray magic(kMagic);
    const qsizetype start = magic.size() + kNonceSize + kTagSize;
    if (!packet.startsWith(magic) || packet.size() <= start) {
        return false;
    }
    const QByteArray nonce = packet.mid(magic.size(), kNonceSize);
    QByteArray tag = packet.mid(magic.size() + kNonceSize, kTagSize);
    const QByteArray encrypted = packet.mid(start);
    plain.resize(encrypted.size() + EVP_MAX_BLOCK_LENGTH);
    Cipher cipher(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int length = 0, end = 0, aad = 0;
    if (!cipher || EVP_DecryptInit_ex(cipher.get(), EVP_aes_256_gcm(), nullptr, data(key), data(nonce)) != 1
        || EVP_DecryptUpdate(cipher.get(), nullptr, &aad, data(magic), static_cast<int>(magic.size())) != 1
        || EVP_DecryptUpdate(cipher.get(), writable(plain), &length, data(encrypted), static_cast<int>(encrypted.size())) != 1
        || EVP_CIPHER_CTX_ctrl(cipher.get(), EVP_CTRL_GCM_SET_TAG, kTagSize, tag.data()) != 1
        || EVP_DecryptFinal_ex(cipher.get(), writable(plain) + length, &end) != 1) {
        wipe(plain);
        return false;
    }
    plain.resize(length + end);
    return true;
}

bool atomicWrite(const QString& path, const QByteArray& bytes)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly)
        && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        && file.write(bytes) == bytes.size() && file.commit();
}

QString entryId(const QString& service, const QString& key)
{
    // JSON's escaping gives a lossless, unambiguous representation of both fields.
    return QString::fromUtf8(QJsonDocument(QJsonArray{service, key}).toJson(QJsonDocument::Compact));
}
} // namespace

PortalCredentialStore::PortalCredentialStore(QString directory, int timeoutMs, CredentialStore* legacy)
    : directory_(std::move(directory)), timeoutMs_(timeoutMs), legacy_(legacy) {}

PortalCredentialStore::~PortalCredentialStore() { wipe(master_); }

bool PortalCredentialStore::unlock()
{
    if (!master_.isEmpty()) {
        return true;
    }
    if (busy_ || !PortalRequest::offers(QString::fromLatin1(kInterface))) {
        return false;
    }
    QScopedValueRollback guard(busy_, true);
    // The portal writes to a pipe. Drain while the request runs, so even
    // a secret larger than the pipe buffer cannot deadlock the backend.
    // No raw key is ever written to disk.
    int fds[2];
    if (pipe(fds) != 0) {
        return false;
    }
    if (fcntl(fds[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(fds[1], F_SETFD, FD_CLOEXEC) < 0
        || fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    QByteArray raw;
    bool tooLarge = false;
    bool closed = false;
    bool readError = false;
    const auto drain = [&] {
        char buffer[4096];
        ssize_t got = 0;
        do {
            got = read(fds[0], buffer, sizeof(buffer));
            if (got > 0) {
                if (raw.size() + got > 65536) {
                    tooLarge = true;
                    break;
                }
                raw.append(buffer, static_cast<qsizetype>(got));
                OPENSSL_cleanse(buffer, sizeof(buffer));
            }
        } while (got > 0 || (got < 0 && errno == EINTR));
        OPENSSL_cleanse(buffer, sizeof(buffer));
        closed = got == 0;
        readError = got < 0 && errno != EAGAIN && errno != EWOULDBLOCK;
    };
    QVariantMap options;
    QFile token(QDir(directory_).filePath(QString::fromLatin1(kTokenName)));
    if (token.open(QIODevice::ReadOnly) && token.size() <= 65536) {
        options.insert(QStringLiteral("token"), QString::fromUtf8(token.readAll()));
    }
    QEventLoop loop;
    QObject context;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QSocketNotifier notifier(fds[0], QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &loop, [&] {
        drain();
        if (closed) {
            notifier.setEnabled(false);
        }
        if (tooLarge || readError) {
            loop.quit();
        }
    });
    bool granted = false;
    PortalRequest::call(QString::fromLatin1(kInterface), QStringLiteral("RetrieveSecret"),
        {QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]))}, options, &context,
        [&](bool answer, const QVariantMap& results) {
            granted = answer;
            if (answer) {
                portalToken_ = results.value(QStringLiteral("token")).toString();
            }
            loop.quit();
        });
    close(fds[1]);
    timeout.start(timeoutMs_);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    notifier.setEnabled(false);
    drain();
    close(fds[0]);
    if (!granted || tooLarge || readError || raw.size() < kMinimumSecretSize) {
        wipe(raw);
        return false;
    }
    master_ = deriveKey(raw);
    wipe(raw);
    return !master_.isEmpty();
}

bool PortalCredentialStore::load(QJsonObject& entries)
{
    if (!unlock()) {
        return false;
    }
    QFile file(QDir(directory_).filePath(QString::fromLatin1(kVaultName)));
    if (!file.exists()) {
        entries = {};
    } else {
        if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxVaultSize) {
            return false;
        }
        QByteArray plain;
        if (!decrypt(master_, file.readAll(), plain)) {
            return false;
        }
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(plain, &error);
        wipe(plain);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            return false;
        }
        entries = doc.object();
    }
    // Preserve the returned identifier only after the key can authenticate
    // an existing vault. An incorrect new key must not hide the old one.
    if (!portalToken_.isEmpty() && QDir().mkpath(directory_)) {
        if (!atomicWrite(QDir(directory_).filePath(QString::fromLatin1(kTokenName)), portalToken_.toUtf8())) {
            return false;
        }
        portalToken_.clear();
    }
    return true;
}

bool PortalCredentialStore::save(const QJsonObject& entries)
{
    QByteArray plain = QJsonDocument(entries).toJson(QJsonDocument::Compact);
    if (plain.size() > kMaxVaultSize - 64) {
        wipe(plain);
        return false;
    }
    const QByteArray packet = encrypt(master_, plain);
    wipe(plain);
    return !packet.isEmpty() && atomicWrite(QDir(directory_).filePath(QString::fromLatin1(kVaultName)), packet);
}

bool PortalCredentialStore::store(const QString& service, const QString& key, const QString& secret)
{
    QJsonObject entries;
    if (QDir().mkpath(directory_) && !busy_) {
        QLockFile lock(QDir(directory_).filePath(QStringLiteral("credentials.lock")));
        if (lock.tryLock(0) && load(entries)) {
            entries.insert(entryId(service, key), secret);
            if (save(entries)) {
                session_.remove(service, key);
                return true;
            }
        }
    }
    // Keep an explicitly session-only copy, but return failure so the UI
    // warns rather than claiming that sign-in was saved permanently.
    session_.store(service, key, secret);
    return false;
}

std::optional<QString> PortalCredentialStore::retrieve(const QString& service, const QString& key)
{
    readFailed_ = false;
    if (const auto cached = session_.retrieve(service, key)) {
        return cached;
    }
    QJsonObject entries;
    if (QDir().mkpath(directory_) && !busy_) {
        QLockFile lock(QDir(directory_).filePath(QStringLiteral("credentials.lock")));
        if (lock.tryLock(0) && load(entries)) {
            const QString id = entryId(service, key);
            const auto value = entries.value(id);
            if (value.isString()) {
                return value.toString();
            }
            // Null is a durable deletion marker, so a previously copied
            // credential cannot reappear from a legacy store on sign-out.
            if (value.isNull()) {
                return std::nullopt;
            }
            if (legacy_ != nullptr) {
                // Only transitional builds with an existing explicit host
                // permission provide this store. Do not remove the old value
                // during migration: a failed portal write or rollback must
                // not lose the old sign-in.
                QScopedValueRollback guard(busy_, true);
                if (const auto old = legacy_->retrieve(service, key)) {
                    entries.insert(id, *old);
                    if (!save(entries)) {
                        readFailed_ = true;
                        return std::nullopt;
                    }
                    return old;
                }
                readFailed_ = legacy_->lastReadFailed();
                return std::nullopt;
            }
        }
    }
    // A missing entry can still be in the legacy host keyring. Never tell
    // the account controller a sign-in has expired merely because of a move
    // to the sandbox vault (or a failed portal request).
    readFailed_ = true;
    return std::nullopt;
}

bool PortalCredentialStore::remove(const QString& service, const QString& key)
{
    session_.remove(service, key);
    QJsonObject entries;
    if (QDir().mkpath(directory_) && !busy_) {
        QLockFile lock(QDir(directory_).filePath(QStringLiteral("credentials.lock")));
        if (lock.tryLock(0) && load(entries)) {
            const QString id = entryId(service, key);
            entries.insert(id, QJsonValue(QJsonValue::Null));
            if (!save(entries)) {
                return false;
            }
            if (legacy_ != nullptr) {
                QScopedValueRollback guard(busy_, true);
                legacy_->remove(service, key);
            }
            return true;
        }
    }
    return false;
}

QString PortalCredentialStore::describe() const
{
    return QObject::tr("your desktop's encrypted credential vault");
}
} // namespace aloha::platform
