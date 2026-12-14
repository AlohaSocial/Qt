// SPDX-License-Identifier: MIT
#pragma once

// 05 §7 — v2 grouped where the server has it, v1 otherwise. Groups render as
// one row; mentions, polls, edits and moderation decisions never group.

#include "aloha/html/Parser.h"
#include "aloha/models/Notification.h"

#include <QAbstractListModel>

namespace aloha::ui {

class NotificationModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int unread READ unread NOTIFY unreadChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        KindRole,
        SummaryRole,
        AuthorNameRole,
        AvatarInitialsRole,
        AvatarHueRole,
        AvatarUrlRole,
        TimeAgoRole,
        GroupCountRole,
        StatusExcerptRole,
        StatusIdRole,
        GlyphRole,
        TintRole,
    };

    explicit NotificationModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setNotifications(QList<models::Notification>);
    [[nodiscard]] int unread() const { return unread_; }
    void setUnread(int);

    /// 05 §7 — filter chips across the top: All · Mentions · Boosts ·
    /// Favourites · Follows · Polls · Updates.
    [[nodiscard]] QString filter() const { return filter_; }
    void setFilter(const QString&);
    [[nodiscard]] static QStringList filterNames();
    [[nodiscard]] static QStringList typesFor(const QString& filter);

Q_SIGNALS:
    void countChanged();
    void unreadChanged();
    void filterChanged();

private:
    struct Row {
        models::Notification notification;
        QString summary;
        QString excerpt;
        QString initials;
        int hue = 0;
    };
    void rebuild();

    QList<models::Notification> source_;
    QList<Row> rows_;
    QString filter_ = QStringLiteral("All");
    int unread_ = 0;
};

}  // namespace aloha::ui
