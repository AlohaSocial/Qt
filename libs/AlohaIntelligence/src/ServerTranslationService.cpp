// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/intelligence/ServerTranslationService.h"

#include "aloha/network/ApiClient.h"

#include <QCoreApplication>
#include <QJsonObject>

namespace aloha::intelligence {

// The strings below name their context: lupdate reads this class's own
// translate() method as a translation call and loses track of tr()'s.

using network::Endpoint;

ServerTranslationService::ServerTranslationService(network::ApiClient* client,
                                                   QObject* parent)
    : TranslationService(parent), client_(client)
{
}

void ServerTranslationService::setCapabilities(const models::ServerCapabilities& caps)
{
    capabilities_ = caps;
    // A server that has lost its provider must not answer from a cache built
    // when it had one.
    if (!isAvailable()) {
        clearCache();
    }
}

void ServerTranslationService::setEnabled(bool enabled)
{
    enabled_ = enabled;
    if (!enabled_) {
        // 10 §2 — with the toggle off the app has no translation UI at all,
        // and holding results for a feature that is switched off would be a
        // small lie about what the app is keeping.
        clearCache();
    }
}

QString ServerTranslationService::cacheKey(const QString& statusId,
                                           const QString& targetLanguage)
{
    return statusId + u'\x1f' + targetLanguage;
}

std::optional<Translation> ServerTranslationService::cached(
    const QString& statusId, const QString& targetLanguage) const
{
    const auto it = cache_.constFind(cacheKey(statusId, targetLanguage));
    if (it == cache_.cend()) {
        return std::nullopt;
    }
    return *it;
}

void ServerTranslationService::clearCache() { cache_.clear(); }

void ServerTranslationService::forget(const QString& statusId)
{
    // The undo drops every target for this status, because the person undid
    // the translation rather than one language of it.
    const QString prefix = statusId + u'\x1f';
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it.key().startsWith(prefix)) {
            it = cache_.erase(it);
        } else {
            ++it;
        }
    }
}

void ServerTranslationService::translate(const QString& statusId,
                                         const QString& sourceLanguage,
                                         const QString& targetLanguage)
{
    Q_UNUSED(sourceLanguage)

    if (!enabled_ || !isAvailable()) {
        Q_EMIT failed(statusId, QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "Translation is not switched on for this account."));
        return;
    }
    if (statusId.isEmpty() || targetLanguage.isEmpty()) {
        Q_EMIT failed(statusId, QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "There is no language to translate into."));
        return;
    }
    if (const auto hit = cached(statusId, targetLanguage)) {
        Q_EMIT translated(statusId, *hit);
        return;
    }
    if (client_ == nullptr) {
        Q_EMIT failed(statusId, QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "Not connected to a server."));
        return;
    }

    client_->send(Endpoint::statuses::translate(statusId, targetLanguage))
        .then(this, [this, statusId, targetLanguage](
                        const network::Result<network::Response>& r) {
            if (!r) {
                // 10 §3 — availability is re-checked at use time, and a
                // server that lost its provider mid-session answers 503. The
                // action stops there, with that message, and nothing falls
                // through to a local model because there is none.
                const QString reason =
                    r.error().httpStatus == 503
                        ? QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "Your server can't translate that right now.")
                        : (r.error().serverMessage.isEmpty() ? r.error().toString()
                                                             : r.error().serverMessage);
                Q_EMIT failed(statusId, reason);
                return;
            }
            const QJsonObject object = r->object();
            Translation translation;
            translation.content = object.value(u"content").toString();
            translation.detectedSourceLanguage =
                object.value(u"detected_source_language").toString();
            // 10 §4 — attributed, even though there is only one possible
            // answer here. `provider` is Mastodon's field; Nextcloud Social
            // omits it, and the fallback is still true.
            translation.providerName = object.value(u"provider").toString();
            if (translation.providerName.isEmpty()) {
                translation.providerName = QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "your server");
            }

            if (translation.content.isEmpty()) {
                Q_EMIT failed(statusId, QCoreApplication::translate("aloha::intelligence::ServerTranslationService", "Your server returned an empty "
                                           "translation."));
                return;
            }
            cache_.insert(cacheKey(statusId, targetLanguage), translation);
            Q_EMIT translated(statusId, translation);
        });
}

}  // namespace aloha::intelligence
