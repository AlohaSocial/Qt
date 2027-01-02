// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §5 — tokens, client ids and client secrets live in the OS credential
// store, never in the database or a plaintext file.
//
// Each OS store is used directly rather than through QtKeychain: it is a
// handful of calls, it keeps the dependency list in 01 §1 shorter, and it is
// exactly what the platform layer is for.
//   macOS    Keychain, through Security.framework
//   Windows  Credential Manager, through wincred.h
//   Linux    the freedesktop Secret Service over the session bus (GNOME
//            Keyring, KDE Wallet, KeePassXC), with the memory store when no
//            provider is running; a sandbox uses the Secret portal and an
//            authenticated encrypted local vault instead

#include <QHash>
#include <QString>

#include <optional>

namespace aloha::platform {

class CredentialStore {
public:
    virtual ~CredentialStore() = default;

    /// `key` is the account UUID, never the handle — a handle can change.
    virtual bool store(const QString& service, const QString& key,
                       const QString& secret) = 0;
    [[nodiscard]] virtual std::optional<QString> retrieve(const QString& service,
                                                          const QString& key) = 0;
    virtual bool remove(const QString& service, const QString& key) = 0;
    /// After a retrieve() that returned nothing: true when the store could
    /// not be read — it is locked, its prompt was dismissed, it did not
    /// answer — rather than the secret not being there. What could not be
    /// read must never be treated as gone.
    [[nodiscard]] virtual bool lastReadFailed() const { return false; }

    /// False where no secure store exists — a headless session, a container,
    /// a desktop with no Secret Service provider. The app then says so once
    /// and offers to hold the sign-in for this session only; it never
    /// silently writes a token to a file. 03 §5 / 11 §3.
    [[nodiscard]] virtual bool isSecure() const = 0;
    [[nodiscard]] virtual QString describe() const = 0;

    [[nodiscard]] static CredentialStore& instance();
    /// Replaces the store instance() returns, or restores the platform one
    /// with nullptr. For tests: a suite that signs in and out must never
    /// touch the person's real keychain.
    static void setOverride(CredentialStore*);

private:
    /// The OS store, or the memory store where none is available.
    [[nodiscard]] static CredentialStore& platformInstance();

public:
    static constexpr auto kTokenService  = "com.nextcloud.AlohaSocial.token";
    static constexpr auto kClientService = "com.nextcloud.AlohaSocial.client";
};

/// Session-only store. Nothing reaches disk: the sign-in is held in memory
/// and is gone on quit, which the UI states plainly rather than pretending
/// the token was stored. Also what tests install through setOverride().
class MemoryCredentialStore : public CredentialStore {
public:
    bool store(const QString& service, const QString& key,
               const QString& secret) override;
    [[nodiscard]] std::optional<QString> retrieve(const QString& service,
                                                  const QString& key) override;
    bool remove(const QString& service, const QString& key) override;
    [[nodiscard]] bool isSecure() const override { return false; }
    [[nodiscard]] QString describe() const override;
    [[nodiscard]] bool isEmpty() const { return secrets_.isEmpty(); }

private:
    QHash<QString, QString> secrets_;
};

}  // namespace aloha::platform
