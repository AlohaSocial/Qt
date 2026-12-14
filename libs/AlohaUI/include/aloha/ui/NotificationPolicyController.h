// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G69 — who may notify the reader, and what was held back. The policy's
// five decisions ("accept", "filter", "drop") and the requests the filter
// held, each from one account, to accept or dismiss. On Nextcloud Social
// "drop" behaves as "filter" (05 §7).

#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

namespace aloha::ui {

class NotificationPolicyController : public QObject {
    Q_OBJECT
    /// {for_not_following, for_not_followers, for_new_accounts,
    ///  for_private_mentions, for_limited_accounts} → "accept"|"filter"|"drop"
    Q_PROPERTY(QVariantMap policy READ policy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY changed)
    /// [{id, accountId, name, handle, avatar, count, excerpt}]
    Q_PROPERTY(QVariantList requests READ requests NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)

public:
    explicit NotificationPolicyController(QObject* parent = nullptr);
    void setClient(network::ApiClient*);

    [[nodiscard]] QVariantMap policy() const { return policy_; }
    [[nodiscard]] bool available() const { return available_; }
    [[nodiscard]] int pendingCount() const { return pending_; }
    [[nodiscard]] QVariantList requests() const { return requests_; }
    [[nodiscard]] bool loading() const { return loading_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setPolicyValue(const QString& key, const QString& value);
    Q_INVOKABLE void loadRequests();
    Q_INVOKABLE void accept(const QString& id);
    Q_INVOKABLE void dismiss(const QString& id);
    void clear();

Q_SIGNALS:
    void changed();
    /// An accepted request's notifications now belong in Activities.
    void accepted();

private:
    void decide(const QString& id, bool accept);

    network::ApiClient* client_ = nullptr;
    QVariantMap policy_;
    QVariantList requests_;
    int pending_ = 0;
    bool available_ = false;
    bool loading_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
