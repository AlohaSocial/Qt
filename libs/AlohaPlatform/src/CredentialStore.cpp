// SPDX-License-Identifier: MIT
#include "aloha/platform/CredentialStore.h"

#include <QHash>
#include <QObject>

namespace aloha::platform {
namespace {

/// Session-only fallback. Nothing reaches disk: the sign-in is held in memory
/// and is gone on quit, which the UI states plainly rather than pretending
/// the token was stored.
class MemoryCredentialStore final : public CredentialStore {
public:
    bool store(const QString& service, const QString& key,
               const QString& secret) override
    {
        secrets_.insert(service + u'\u0000' + key, secret);
        return true;
    }

    std::optional<QString> retrieve(const QString& service,
                                    const QString& key) override
    {
        const auto it = secrets_.constFind(service + u'\u0000' + key);
        return it == secrets_.constEnd() ? std::nullopt : std::optional{*it};
    }

    bool remove(const QString& service, const QString& key) override
    {
        return secrets_.remove(service + u'\u0000' + key) > 0;
    }

    [[nodiscard]] bool isSecure() const override { return false; }
    [[nodiscard]] QString describe() const override
    {
        return QObject::tr("this session only");
    }

private:
    QHash<QString, QString> secrets_;
};

}  // namespace

#if !defined(Q_OS_MACOS)
CredentialStore& CredentialStore::instance()
{
    // Windows Credential Manager and libsecret belong here. Until they are
    // written the app runs, and says the sign-in will not survive a restart.
    static MemoryCredentialStore store;
    return store;
}
#endif

}  // namespace aloha::platform
