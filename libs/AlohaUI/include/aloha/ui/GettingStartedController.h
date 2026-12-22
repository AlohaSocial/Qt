// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The first look at a new account's empty home feed: a few hashtags, some
// people, the way over from another network. Offered once per account, when
// it hardly follows anybody, and never again after it was closed, however
// that happened. The rules are the Apple app's (GettingStartedView).

#include "aloha/models/Account.h"
#include "aloha/network/ApiClient.h"
#include "aloha/ui/AccountListModel.h"

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class GettingStartedController : public QObject {
    Q_OBJECT

    /// The account these steps are for.
    Q_PROPERTY(QString accountId READ accountId NOTIFY accountChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /// The pages worth showing, in order: "interests", "people",
    /// "bringFollows". A server with nothing for a page has no such page.
    Q_PROPERTY(QStringList steps READ steps NOTIFY changed)
    /// [{name, followed}]
    Q_PROPERTY(QVariantList tags READ tags NOTIFY changed)
    Q_PROPERTY(aloha::ui::AccountListModel* people READ people CONSTANT)
    /// [{slug, name, detail, size, state: "" | "busy" | "done"}]
    Q_PROPERTY(QVariantList packs READ packs NOTIFY changed)

public:
    /// Following this many or fewer is a new account.
    static constexpr int kFewFollows = 2;

    explicit GettingStartedController(QObject* parent = nullptr);

    /// The account showing; an empty id when nobody is signed in.
    void setAccount(network::ApiClient*, const QString& accountId, bool isNextcloudSocial);
    /// The account as its server just described it: offers itself where it
    /// is wanted and was not before.
    void consider(const models::Account& me);
    [[nodiscard]] bool settled() const;

    [[nodiscard]] QString accountId() const { return accountId_; }
    [[nodiscard]] bool loading() const { return pending_ > 0; }
    [[nodiscard]] QStringList steps() const;
    [[nodiscard]] QVariantList tags() const { return tags_; }
    [[nodiscard]] AccountListModel* people() { return &people_; }
    [[nodiscard]] QVariantList packs() const { return packs_; }

    /// Asks the server what it has to offer.
    Q_INVOKABLE void load();
    Q_INVOKABLE void toggleTag(const QString& name);
    /// Everybody in a starter pack.
    Q_INVOKABLE void followPack(const QString& slug);
    /// Done, skipped or closed: not offered to that account again. Named,
    /// because the closing may be a switch to another account.
    Q_INVOKABLE void settle(const QString& accountId);

Q_SIGNALS:
    void changed();
    void accountChanged();
    void offered();
    /// Closed after following something: Home has more to show now.
    void followsChanged();
    void actionFailed(const QString& reason);

private:
    void setPackState(const QString& slug, const QString& state);
    void finishedOne();

    network::ApiClient* client_ = nullptr;
    QString accountId_;
    bool nextcloudSocial_ = false;
    /// Bumped by load() and by a change of account: late answers are dropped.
    int generation_ = 0;
    int pending_ = 0;
    bool followed_ = false;
    QVariantList tags_;
    QVariantList packs_;
    AccountListModel people_;
};

}  // namespace aloha::ui
