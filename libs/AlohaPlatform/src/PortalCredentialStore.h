// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/platform/CredentialStore.h"
#include <QByteArray>
#include <QJsonObject>

namespace aloha::platform {

/// The Secret portal supplies a per-application master secret. The vault is
/// authenticated and encrypted on disk; no token or master secret is stored
/// in plaintext. Failed unlocks never replace the previous vault.
class PortalCredentialStore final : public CredentialStore {
public:
    explicit PortalCredentialStore(QString directory, int timeoutMs = 10000,
                                   CredentialStore* legacy = nullptr);
    ~PortalCredentialStore() override;
    bool store(const QString& service, const QString& key, const QString& secret) override;
    std::optional<QString> retrieve(const QString& service, const QString& key) override;
    bool remove(const QString& service, const QString& key) override;
    bool lastReadFailed() const override { return readFailed_; }
    bool isSecure() const override { return !master_.isEmpty(); }
    QString describe() const override;
private:
    bool unlock();
    bool load(QJsonObject& entries);
    bool save(const QJsonObject& entries);
    QString directory_;
    QByteArray master_;
    QString portalToken_;
    bool busy_ = false;
    bool readFailed_ = false;
    int timeoutMs_;
    MemoryCredentialStore session_;
    CredentialStore* legacy_;
};

} // namespace aloha::platform
