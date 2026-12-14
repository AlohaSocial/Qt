// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G78, G79 — the person's filters (filters v2): listed, created, edited and
// removed here, and applied to every list on this side (TimelineModel::
// setFilters), so cached rows are filtered too.

#include "aloha/models/Filter.h"
#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class FiltersController : public QObject {
    Q_OBJECT
    /// [{id, title, action ("warn"|"hide"), contexts: [..], keywords: [{id,
    /// keyword, wholeWord}], postCount, expiresAt}]
    Q_PROPERTY(QVariantList filters READ filters NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)

public:
    explicit FiltersController(QObject* parent = nullptr);
    void setClient(network::ApiClient*);

    [[nodiscard]] QVariantList filters() const;
    [[nodiscard]] const QList<models::FilterV2>& list() const { return filters_; }
    [[nodiscard]] bool loading() const { return loading_; }

    Q_INVOKABLE void refresh();
    /// Signed out or another account: nothing filters until refreshed.
    void clear();
    /// Creates (no id) or updates (id) from the map filters() gives.
    /// `contexts` are "home", "notifications", "public", "thread", "account";
    /// `expiresIn` seconds, 0 for never.
    Q_INVOKABLE void save(const QVariantMap& filter);
    Q_INVOKABLE void remove(const QString& id);
    /// G79 — the post into an existing filter, or into a new one titled
    /// `newTitle` (hidden everywhere) when filterId is empty.
    Q_INVOKABLE void filterPost(const QString& filterId, const QString& statusId,
                                const QString& newTitle = {});

Q_SIGNALS:
    void changed();
    void message(const QString& text);

private:
    network::ApiClient* client_ = nullptr;
    QList<models::FilterV2> filters_;
    bool loading_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
