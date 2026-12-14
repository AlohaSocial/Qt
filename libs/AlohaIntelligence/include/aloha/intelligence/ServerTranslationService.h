// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 10 §4 — the one concrete implementation: POST /api/v1/statuses/{nid}/
// translate, through the instance's own provider. On a Nextcloud instance
// this is the better of the Apple app's two translation paths, because the
// administrator chose the provider rather than the device choosing a language
// pack.

#include "aloha/intelligence/TranslationService.h"

#include <QHash>

namespace aloha::network {
class ApiClient;
}

namespace aloha::intelligence {

class ServerTranslationService : public TranslationService {
    Q_OBJECT

public:
    explicit ServerTranslationService(network::ApiClient* client,
                                      QObject* parent = nullptr);

    void setCapabilities(const models::ServerCapabilities&);
    [[nodiscard]] const models::ServerCapabilities& capabilities() const
    {
        return capabilities_;
    }
    [[nodiscard]] bool isAvailable() const
    {
        return TranslationService::isAvailable(capabilities_);
    }

    /// 10 §2 — opt-in, per account, off until switched on. With this false
    /// the app has no translation UI at all.
    void setEnabled(bool);
    [[nodiscard]] bool isEnabled() const { return enabled_; }

    void translate(const QString& statusId, const QString& sourceLanguage,
                   const QString& targetLanguage) override;
    void forget(const QString& statusId) override;

    /// 10 §4 — cached for the session against status id and target language,
    /// so scrolling back does not re-translate. Never persisted: a
    /// translation is not the post.
    [[nodiscard]] std::optional<Translation> cached(const QString& statusId,
                                                    const QString& targetLanguage) const;
    void clearCache();
    [[nodiscard]] int cacheSize() const { return static_cast<int>(cache_.size()); }

private:
    [[nodiscard]] static QString cacheKey(const QString& statusId,
                                          const QString& targetLanguage);

    network::ApiClient* client_ = nullptr;
    models::ServerCapabilities capabilities_;
    QHash<QString, Translation> cache_;
    bool enabled_ = false;
};

}  // namespace aloha::intelligence
