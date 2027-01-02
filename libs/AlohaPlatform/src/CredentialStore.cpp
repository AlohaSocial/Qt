// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/CredentialStore.h"

#include <QElapsedTimer>
#include <QObject>

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
#include "SecretServiceCredentialStore.h"
#include "PortalCredentialStore.h"
#include <QFile>
#include <QStandardPaths>
#include <QSettings>
#include <memory>
#endif

namespace aloha::platform {
namespace {

CredentialStore* g_override = nullptr;

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
/// Stands in while no keyring answers. What it does not hold may well be in
/// the keyring, so a miss is "could not be read", never "not there".
class NoKeyringStore final : public MemoryCredentialStore {
public:
    [[nodiscard]] bool lastReadFailed() const override { return true; }
};
#endif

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
    if (qEnvironmentVariable("SNAP_NAME") == QStringLiteral("aloha-social")) {
        // Snap's desktop interface grants the scoped Secret portal. Do not
        // ask for broad password-manager-service access or migrate a host keyring.
        static PortalCredentialStore vault(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        return vault;
    }
    if (QFile::exists(QStringLiteral("/.flatpak-info"))) {
        // During a transition an existing installation may still already
        // have explicit access to the host keyring. Copy existing items only
        // under that permission. A minimal-permission sandbox never contacts
        // the host keyring, and no new permission is requested.
        static const bool legacyAllowed = [] {
            QSettings metadata(QStringLiteral("/.flatpak-info"), QSettings::IniFormat);
            return metadata.value(QStringLiteral("Session Bus Policy/org.freedesktop.secrets"))
                .toString() == QLatin1String("talk");
        }();
        static std::unique_ptr<SecretServiceCredentialStore> legacy = legacyAllowed
            ? std::make_unique<SecretServiceCredentialStore>() : nullptr;
        static PortalCredentialStore vault(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), 10000,
            legacy.get());
        return vault;
    }
    // The system keyring when a Secret Service provider is there; otherwise
    // (a headless session, a container, a bare window manager) the sign-in
    // is held for this session only and Settings says so.
    // An app started at login can be up before the keyring is, so "none"
    // is asked again, now and then, until something is kept in memory.
    static SecretServiceCredentialStore secretService;
    static NoKeyringStore memory;
    static bool found = secretService.available();
    static QElapsedTimer asked = [] { QElapsedTimer t; t.start(); return t; }();
    if (!found && memory.isEmpty() && asked.elapsed() > 5000) {
        found = secretService.available();
        asked.restart();
    }
    return found ? static_cast<CredentialStore&>(secretService) : memory;
}
#elif !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
CredentialStore& CredentialStore::platformInstance()
{
    static MemoryCredentialStore store;
    return store;
}
#endif

}  // namespace aloha::platform
