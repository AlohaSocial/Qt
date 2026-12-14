// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §7 — v2 grouped where the server has it, v1 otherwise. Groups render as
// one row; mentions, polls, edits and moderation decisions never group.

#include "aloha/html/Parser.h"
#include "aloha/models/Notification.h"

#include <QAbstractListModel>

#include <functional>
#include <optional>

namespace aloha::ui {

/// "Alice and 3 others liked your post": the row's first line, and the
/// desktop notification's title (G65). The web app's words for each kind,
/// Nextcloud Social's own kinds included (G67).
[[nodiscard]] QString notificationSummary(const models::Notification&);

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
        // ---- G67 ------------------------------------------------------------
        /// The first person in the row, whose profile the avatar opens.
        AccountIdRole,
        /// "Today", "This week" or "Earlier": the web app's day sections.
        DayRole,
        /// What a click on the row opens: "status", "profile" or "".
        OpensRole,
        /// A mention's conversation can be muted from the row's menu.
        CanMuteRole,
        MutedRole,
        /// v2: the group key, for "Everyone in this activity"; empty for a
        /// row that is one notification.
        GroupKeyRole,
        /// How many more people the group holds than the row names.
        OthersRole,
    };

    explicit NotificationModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// Replaces the list (a new filter): a reset.
    void setNotifications(QList<models::Notification>);
    /// G68 — an older page, below what is shown. A row already shown (a
    /// group that reappears) is not added twice.
    void appendNotifications(const QList<models::Notification>&);
    /// A poll's first page over what is shown: rows it brings replace their
    /// old copies and go first; older pages already loaded stay below.
    /// Nothing moves when nothing changed, and the view is told what was
    /// inserted, moved or changed rather than reset, so a reader further
    /// down stays where they are (finding 14).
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

    /// The post a notification carries, by its id — so a post opened from
    /// Activities (or a desktop notification) paints at once.
    [[nodiscard]] std::optional<models::Status> statusById(const QString& id) const;
    /// Applies a change to every copy of the post the list holds.
    void modifyStatus(const QString& id, const std::function<void(models::Status&)>&);
    /// Every notification held, newest first, whatever the filter shows.
    [[nodiscard]] const QList<models::Notification>& all() const { return source_; }

    /// 05 §7 — filter chips across the top: All · Mentions · Boosts ·
    /// Favourites · Follows · Polls · Updates.
    [[nodiscard]] QString filter() const { return filter_; }
    void setFilter(const QString&);
    [[nodiscard]] static QStringList filterNames();
    [[nodiscard]] static QStringList typesFor(const QString& filter);
    /// The web app's day buckets: "today", "week" (the six days before) or
    /// "earlier", on the reader's own calendar.
    [[nodiscard]] static QString dayOf(const QDateTime& when, const QDateTime& now);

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
    [[nodiscard]] static Row makeRow(const models::Notification&);
    [[nodiscard]] bool shows(const models::Notification&) const;
    void rebuild();
    /// Turns rows_ into `wanted` with inserts, moves, removals and changes.
    void applyRows(QList<Row> wanted);

    QList<models::Notification> source_;
    QList<Row> rows_;
    QString filter_ = QStringLiteral("All");
    QString readMarker_;
    int unread_ = 0;
};

}  // namespace aloha::ui
