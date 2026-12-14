// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/CredentialStore.h"

#include <QObject>

namespace aloha::platform {
namespace {

CredentialStore* g_override = nullptr;

}  // namespace

bool MemoryCredentialStore::store(const QString& service, const QString& key,
                                  const QString& secret)
{
    secrets_.insert(service + u'\u0000' + key, secret);
    return true;
}

std::optional<QString> MemoryCredentialStore::retrieve(const QString& service,
                                                       const QString& key)
{
    const auto it = secrets_.constFind(service + u'\u0000' + key);
    return it == secrets_.constEnd() ? std::nullopt : std::optional{*it};
}

bool MemoryCredentialStore::remove(const QString& service, const QString& key)
{
    return secrets_.remove(service + u'\u0000' + key) > 0;
}

QString MemoryCredentialStore::describe() const
{
    return QObject::tr("this session only");
}

void CredentialStore::setOverride(CredentialStore* store)
{
    g_override = store;
}

CredentialStore& CredentialStore::instance()
{
    if (g_override != nullptr) {
        return *g_override;
    }
    return platformInstance();
}

#if !defined(Q_OS_MACOS)
CredentialStore& CredentialStore::platformInstance()
{
    // Windows Credential Manager and libsecret belong here. Until they are
    // written the app runs, and says the sign-in will not survive a restart.
    static MemoryCredentialStore store;
    return store;
}
#endif

}  // namespace aloha::platform
