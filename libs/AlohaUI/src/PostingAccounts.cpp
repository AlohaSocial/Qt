// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/PostingAccounts.h"

#include "aloha/platform/CredentialStore.h"

#include <QLocale>
#include <QSettings>

namespace aloha::ui {

PostingAccounts::PostingAccounts(store::AccountRepository* accounts, QNetworkAccessManager* network,
                                 QObject* parent)
    : QObject(parent), accounts_(accounts), network_(network)
{
    if (accounts_ != nullptr) {
        connect(accounts_, &store::AccountRepository::accountsChanged, this,
                &PostingAccounts::changed);
    }
}

PostingAccount PostingAccounts::describe(const store::StoredAccount& a)
{
    PostingAccount p;
    p.id = a.id;
    p.serverAccountId = a.serverAccountId;
    p.handle = a.handle;
    p.name = a.displayName;
    p.avatar = a.avatarUrl;
    p.capabilities = a.capabilities;
    p.signedIn = !a.needsReauthentication;
    // Settings → Posting, as SettingsController keeps it per account.
    const QSettings settings;
    const auto choice = [&settings, &a](const char* key, const QVariant& fallback) {
        return settings.value(QStringLiteral("accounts/%1/account/%2").arg(a.id, QLatin1String(key)),
                              fallback);
    };
    p.visibility = choice("defaultVisibility", QStringLiteral("public")).toString();
    p.language = choice("defaultLanguage", QLocale().name().left(2)).toString();
    p.sensitive = choice("defaultSensitive", false).toBool();
    return p;
}

PostingAccounts::Entry& PostingAccounts::entry(const store::StoredAccount& a)
{
    Entry& e = entries_[a.id];
    if (e.client == nullptr) {
        e.client = new network::ApiClient(this);
        e.client->setNetworkAccessManager(network_);
        e.uploader = new network::MediaUploader(e.client, this);
        connect(e.client, &network::ApiClient::authenticationFailed, this,
                [this, id = a.id] { Q_EMIT authenticationFailed(id); });
    }
    e.client->setApiBase(a.apiBase);
    e.uploader->setLimits(a.capabilities.limits);
    return e;
}

QList<PostingAccount> PostingAccounts::all() const
{
    QList<PostingAccount> out;
    if (accounts_ != nullptr) {
        for (const store::StoredAccount& a : accounts_->all()) {
            out.append(describe(a));
        }
    }
    return out;
}

std::optional<PostingAccount> PostingAccounts::find(const QString& id)
{
    if (accounts_ == nullptr || id.isEmpty()) {
        return std::nullopt;
    }
    const auto stored = accounts_->byId(id);
    if (!stored || !stored->isValid()) {
        return std::nullopt;
    }
    Entry& e = entry(*stored);
    if (!e.tokenRead) {
        auto& credentials = platform::CredentialStore::instance();
        const auto token = credentials.retrieve(
            QString::fromLatin1(platform::CredentialStore::kTokenService), id);
        // A keyring that is locked now may be open the next time.
        e.tokenRead = token.has_value() || !credentials.lastReadFailed();
        e.client->setAccessToken(token.value_or(QString()));
    }
    PostingAccount p = describe(*stored);
    p.client = e.client;
    p.uploader = e.uploader;
    p.signedIn = e.client->hasToken() && !stored->needsReauthentication;
    return p;
}

PostingAccount PostingAccounts::adopt(const store::StoredAccount& a, const QString& token)
{
    Entry& e = entry(a);
    e.tokenRead = true;
    // Also re-arms the client's one report of a refused sign-in.
    e.client->setAccessToken(token);
    PostingAccount p = describe(a);
    p.client = e.client;
    p.uploader = e.uploader;
    p.signedIn = !token.isEmpty();
    return p;
}

void PostingAccounts::setNextcloudLogin(const QString& id, const QString& user,
                                        const QString& appPassword)
{
    if (const auto it = entries_.constFind(id); it != entries_.cend()) {
        it->client->setNextcloudLogin(user, appPassword);
    }
}

void PostingAccounts::forget(const QString& id)
{
    const Entry e = entries_.take(id);
    if (e.client != nullptr) {
        e.uploader->cancelAll();
        e.client->setAccessToken({});
        e.client->setNextcloudLogin({}, {});
        e.uploader->deleteLater();
        e.client->deleteLater();
    }
}

}  // namespace aloha::ui
