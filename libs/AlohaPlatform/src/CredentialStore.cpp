// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/CredentialStore.h"

#include <QObject>

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
#include "SecretServiceCredentialStore.h"
#endif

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

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
CredentialStore& CredentialStore::platformInstance()
{
    // The system keyring when a Secret Service provider is there; otherwise
    // (a headless session, a container, a bare window manager) the sign-in
    // is held for this session only and Settings says so.
    static SecretServiceCredentialStore secretService;
    static MemoryCredentialStore memory;
    static CredentialStore* const chosen =
        secretService.available() ? static_cast<CredentialStore*>(&secretService)
                                  : &memory;
    return *chosen;
}
#elif !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
CredentialStore& CredentialStore::platformInstance()
{
    static MemoryCredentialStore store;
    return store;
}
#endif

}  // namespace aloha::platform
