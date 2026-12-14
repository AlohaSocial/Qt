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
        /// G15 — newer than the notifications read marker as it stood
        /// when the list was opened (or last marked read).
        UnreadRole,
        /// "You're caught up" sits above this row: the first read one
        /// under unread ones.
        CaughtUpAboveRole,
    };

    explicit NotificationModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setNotifications(QList<models::Notification>);
    /// G68 — an older page, below what is shown. A row already shown (a
    /// group that reappears) is not added twice.
    void appendNotifications(const QList<models::Notification>&);
    /// A poll's first page over what is shown: rows it brings replace their
    /// old copies and go first; older pages already loaded stay below.
    /// Nothing moves when nothing changed.
    void mergeNewest(const QList<models::Notification>&);
    /// The newest notification id held, and the id to page below.
    [[nodiscard]] QString newestId() const;
    [[nodiscard]] QString oldestId() const;
    /// G15 — rows newer than this are drawn unread.
    void setReadMarker(const QString&);
    [[nodiscard]] QString readMarker() const { return readMarker_; }
    /// How many held rows are newer than `marker`: the unread count where
    /// the server has no unread_count route.
    [[nodiscard]] int countNewerThan(const QString& marker) const;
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
    QString readMarker_;
    int unread_ = 0;
};

}  // namespace aloha::ui
