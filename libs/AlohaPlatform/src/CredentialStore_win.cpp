// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/CredentialStore.h"

#include <QByteArray>
#include <QObject>

#include <windows.h>
#include <wincred.h>

namespace aloha::platform {
namespace {

// One generic credential per secret, named "<service>/<account uuid>" — the
// same pair the Keychain uses, so Credential Manager lists them readably.
std::wstring targetName(const QString& service, const QString& key)
{
    return (service + u'/' + key).toStdWString();
}

class WindowsCredentialStore final : public CredentialStore {
public:
    bool store(const QString& service, const QString& key,
               const QString& secret) override
    {
        const QByteArray blob = secret.toUtf8();
        if (blob.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) {
            return false;
        }
        std::wstring target = targetName(service, key);
        std::wstring user = key.toStdWString();

        CREDENTIALW cred{};
        cred.Type = CRED_TYPE_GENERIC;
        cred.TargetName = target.data();
        cred.UserName = user.data();
        cred.CredentialBlobSize = static_cast<DWORD>(blob.size());
        cred.CredentialBlob =
            reinterpret_cast<LPBYTE>(const_cast<char*>(blob.constData()));
        // 03 §5 — LOCAL_MACHINE, not ENTERPRISE: like ThisDeviceOnly on macOS,
        // the token must not roam with the Windows profile to other machines.
        cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
        // CredWriteW replaces an existing credential with the same target.
        return CredWriteW(&cred, 0) != FALSE;
    }

    std::optional<QString> retrieve(const QString& service,
                                    const QString& key) override
    {
        const std::wstring target = targetName(service, key);
        PCREDENTIALW cred = nullptr;
        if (CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred) == FALSE) {
            readFailed_ = GetLastError() != ERROR_NOT_FOUND;
            return std::nullopt;
        }
        readFailed_ = false;
        const QString secret = QString::fromUtf8(
            reinterpret_cast<const char*>(cred->CredentialBlob),
            static_cast<qsizetype>(cred->CredentialBlobSize));
        SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
        CredFree(cred);
        return secret;
    }

    bool remove(const QString& service, const QString& key) override
    {
        const std::wstring target = targetName(service, key);
        if (CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) != FALSE) {
            return true;
        }
        return GetLastError() == ERROR_NOT_FOUND;
    }

    [[nodiscard]] bool lastReadFailed() const override { return readFailed_; }
    [[nodiscard]] bool isSecure() const override { return true; }
    [[nodiscard]] QString describe() const override
    {
        return QObject::tr("Windows Credential Manager");
    }

private:
    bool readFailed_ = false;
};

}  // namespace

CredentialStore& CredentialStore::platformInstance()
{
    static WindowsCredentialStore store;
    return store;
}

}  // namespace aloha::platform
