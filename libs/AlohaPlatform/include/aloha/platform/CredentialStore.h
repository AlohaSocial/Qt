// SPDX-License-Identifier: MIT
#pragma once

// 03 §5 — tokens, client ids and client secrets live in the OS credential
// store, never in the database and never in a file.
//
// macOS Keychain is used directly through Security.framework rather than
// through QtKeychain: it is a handful of calls, it keeps the dependency list
// in 01 §1 shorter, and it is exactly what the platform layer is for.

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

    /// False where no secure store exists — a headless session, a container,
    /// a desktop with no Secret Service provider. The app then says so once
    /// and offers to hold the sign-in for this session only; it never
    /// silently writes a token to a file. 03 §5 / 11 §3.
    [[nodiscard]] virtual bool isSecure() const = 0;
    [[nodiscard]] virtual QString describe() const = 0;

    [[nodiscard]] static CredentialStore& instance();

    static constexpr auto kTokenService  = "com.nextcloud.AlohaSocial.token";
    static constexpr auto kClientService = "com.nextcloud.AlohaSocial.client";
};

}  // namespace aloha::platform
