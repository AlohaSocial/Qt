// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G17 — what the server's team announces to everyone, above My Feed. Unread
// ones show; "Got it" dismisses one on the server; read ones come back with
// "Show read". A server without the route (a 404) simply has none.

#include "aloha/models/Announcement.h"
#include "aloha/network/ApiClient.h"

#include <QAbstractListModel>

namespace aloha::ui {

class AnnouncementsModel : public QAbstractListModel {
    Q_OBJECT
    /// Rows shown now: the unread ones, plus the read ones while showRead.
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY changed)
    /// Some are read, so "Show read" / "Hide read" has something to do.
    Q_PROPERTY(bool hasRead READ hasRead NOTIFY changed)
    Q_PROPERTY(bool showRead READ showRead WRITE setShowRead NOTIFY changed)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        ContentStyledRole,
        ReadRole,
        /// "Until <date>" for one with an end; empty otherwise.
        MetaRole,
        /// [{name, count, me, url}]
        ReactionsRole,
    };

    explicit AnnouncementsModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setClient(network::ApiClient*);
    [[nodiscard]] int unreadCount() const;
    [[nodiscard]] bool hasRead() const;
    [[nodiscard]] bool showRead() const { return showRead_; }
    void setShowRead(bool);
    void setAnnouncements(QList<models::Announcement>);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void clear();
    /// "Got it": read here at once, dismissed on the server.
    Q_INVOKABLE void dismiss(const QString& id);
    /// Adds the reader's reaction, or takes it back if it is theirs.
    Q_INVOKABLE void toggleReaction(const QString& id, const QString& emoji);
    /// The reactions offered when adding one, as Apple offers them.
    Q_INVOKABLE [[nodiscard]] static QStringList defaultReactions();

Q_SIGNALS:
    void changed();
    void failed(const QString& message);

private:
    void rebuild();
    [[nodiscard]] models::Announcement* find(const QString& id);

    network::ApiClient* client_ = nullptr;
    QList<models::Announcement> all_;
    QList<int> shown_;   // indices into all_
    bool showRead_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
