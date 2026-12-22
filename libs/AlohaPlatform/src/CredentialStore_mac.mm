// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/CredentialStore.h"

#include <QByteArray>
#include <QObject>

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace aloha::platform {
namespace {

NSData* dataFrom(const QString& s)
{
    const QByteArray utf8 = s.toUtf8();
    return [NSData dataWithBytes:utf8.constData()
                          length:static_cast<NSUInteger>(utf8.size())];
}

NSString* nsFrom(const QString& s)
{
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

NSMutableDictionary* baseQuery(const QString& service, const QString& key)
{
    NSMutableDictionary* q = [NSMutableDictionary dictionary];
    q[(__bridge id)kSecClass] = (__bridge id)kSecClassGenericPassword;
    q[(__bridge id)kSecAttrService] = nsFrom(service);
    q[(__bridge id)kSecAttrAccount] = nsFrom(key);
    return q;
}

class MacCredentialStore final : public CredentialStore {
public:
    bool store(const QString& service, const QString& key,
               const QString& secret) override
    {
        NSMutableDictionary* query = baseQuery(service, key);
        // Overwrite rather than duplicate: SecItemAdd fails with
        // errSecDuplicateItem on a second sign-in to the same account.
        SecItemDelete((__bridge CFDictionaryRef)query);

        query[(__bridge id)kSecValueData] = dataFrom(secret);
        // 03 §5 — ThisDeviceOnly is deliberate: tokens must not sync to
        // iCloud Keychain or ride an encrypted backup to another machine.
        query[(__bridge id)kSecAttrAccessible] =
            (__bridge id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly;

        return SecItemAdd((__bridge CFDictionaryRef)query, nullptr) == errSecSuccess;
    }

    std::optional<QString> retrieve(const QString& service,
                                    const QString& key) override
    {
        NSMutableDictionary* query = baseQuery(service, key);
        query[(__bridge id)kSecReturnData] = @YES;
        query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;

        CFTypeRef result = nullptr;
        const OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
        readFailed_ = status != errSecSuccess && status != errSecItemNotFound;
        if (status != errSecSuccess) {
            return std::nullopt;
        }
        NSData* data = (__bridge_transfer NSData*)result;
        if (data == nil) {
            return std::nullopt;
        }
        return QString::fromUtf8(static_cast<const char*>(data.bytes),
                                 static_cast<qsizetype>(data.length));
    }

    bool remove(const QString& service, const QString& key) override
    {
        NSMutableDictionary* query = baseQuery(service, key);
        const OSStatus status = SecItemDelete((__bridge CFDictionaryRef)query);
        return status == errSecSuccess || status == errSecItemNotFound;
    }

    [[nodiscard]] bool lastReadFailed() const override { return readFailed_; }
    [[nodiscard]] bool isSecure() const override { return true; }
    [[nodiscard]] QString describe() const override
    {
        return QObject::tr("your Keychain");
    }

private:
    bool readFailed_ = false;
};

}  // namespace

CredentialStore& CredentialStore::platformInstance()
{
    static MacCredentialStore store;
    return store;
}

}  // namespace aloha::platform
