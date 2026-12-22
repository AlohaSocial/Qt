// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The freedesktop.org Secret Service (org.freedesktop.secrets), spoken over
// the session bus with QtDBus — no libsecret, no QtKeychain. GNOME Keyring,
// KDE Wallet (Plasma 6) and KeePassXC all provide it.
// Spec: https://specifications.freedesktop.org/secret-service-spec/latest/

#include "aloha/platform/CredentialStore.h"

#include <QDBusConnection>
#include <QDBusObjectPath>

namespace aloha::platform {

class SecretServiceCredentialStore final : public CredentialStore {
public:
    explicit SecretServiceCredentialStore(
        QDBusConnection bus = QDBusConnection::sessionBus());

    /// True when a Secret Service provider answers on the bus (D-Bus
    /// activation starts one if it is installed but not running).
    [[nodiscard]] bool available() const;

    bool store(const QString& service, const QString& key,
               const QString& secret) override;
    [[nodiscard]] std::optional<QString> retrieve(const QString& service,
                                                  const QString& key) override;
    bool remove(const QString& service, const QString& key) override;
    [[nodiscard]] bool lastReadFailed() const override { return readFailed_; }
    [[nodiscard]] bool isSecure() const override { return true; }
    [[nodiscard]] QString describe() const override;

    /// How long a keyring unlock prompt may stay open before giving up.
    void setPromptTimeout(int ms) { promptTimeoutMs_ = ms; }

private:
    [[nodiscard]] QDBusObjectPath openSession() const;
    void closeSession(const QDBusObjectPath& session) const;
    [[nodiscard]] bool unlock(const QList<QDBusObjectPath>& objects) const;
    [[nodiscard]] bool completePrompt(const QDBusObjectPath& prompt) const;
    [[nodiscard]] QList<QDBusObjectPath> search(const QString& service,
                                                const QString& key,
                                                bool unlockLocked) const;

    mutable QDBusConnection bus_;  // connect() is not const
    mutable bool readFailed_ = false;
    int promptTimeoutMs_ = 120000;
};

}  // namespace aloha::platform
