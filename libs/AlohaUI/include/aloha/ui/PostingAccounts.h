// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §6, 07 §5 — whoever a post goes out as keeps a connection of their own.
// The session has one client and changes its sign-in when another account is
// shown; what is being written, uploaded or waiting must not change with it.
// So every account gets a client and an uploader here, made when first
// needed, that are only ever signed in as that account.

#include "aloha/models/ServerCapabilities.h"
#include "aloha/network/ApiClient.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/store/AccountRepository.h"

#include <QHash>
#include <QObject>

#include <optional>

namespace aloha::ui {

/// An account as something to post with.
struct PostingAccount {
    QString id;                 ///< this computer's id for it; empty is nobody
    QString serverAccountId;
    QString handle;             ///< alice@cloud.example
    QString name;
    QString avatar;
    network::ApiClient* client = nullptr;
    network::MediaUploader* uploader = nullptr;
    models::ServerCapabilities capabilities;
    bool signedIn = false;
    /// What a new post by this account starts as.
    QString visibility = QStringLiteral("public");
    QString language;
    bool sensitive = false;
};

class PostingAccounts : public QObject {
    Q_OBJECT

public:
    PostingAccounts(store::AccountRepository* accounts, QNetworkAccessManager* network,
                    QObject* parent = nullptr);

    /// Everybody signed in on this computer, in the account list's order,
    /// without connecting anybody.
    [[nodiscard]] QList<PostingAccount> all() const;
    /// One of them, connected. Nothing when there is no such account.
    [[nodiscard]] std::optional<PostingAccount> find(const QString& id);
    /// The account the session shows, whose sign-in it has just read or
    /// lost (an empty token).
    PostingAccount adopt(const store::StoredAccount&, const QString& token);
    /// The Nextcloud login of the Nextcloud this account lives on.
    void setNextcloudLogin(const QString& id, const QString& user, const QString& appPassword);
    /// Signed out: nothing more is sent as this account.
    void forget(const QString& id);

Q_SIGNALS:
    /// A server refused this account's sign-in.
    void authenticationFailed(const QString& id);
    /// Somebody signed in or out, or their name or picture changed.
    void changed();

private:
    struct Entry {
        network::ApiClient* client = nullptr;
        network::MediaUploader* uploader = nullptr;
        bool tokenRead = false;
    };
    Entry& entry(const store::StoredAccount&);
    [[nodiscard]] static PostingAccount describe(const store::StoredAccount&);

    store::AccountRepository* accounts_ = nullptr;
    QNetworkAccessManager* network_ = nullptr;
    QHash<QString, Entry> entries_;
};

}  // namespace aloha::ui
