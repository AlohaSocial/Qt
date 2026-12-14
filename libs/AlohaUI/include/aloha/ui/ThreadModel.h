// SPDX-License-Identifier: MIT
#pragma once

// 05 §5 — ancestors above, the focused status enlarged in the middle,
// descendants below as an indented tree. Indentation is capped at 5 levels
// with a thread line; deeper replies collapse.

#include "aloha/html/Parser.h"
#include "aloha/models/Status.h"
#include "aloha/ui/TimelineModel.h"

#include <QAbstractListModel>

namespace aloha::ui {

class ThreadModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY loadingChanged)
    Q_PROPERTY(int focusedRow READ focusedRow NOTIFY countChanged)
    /// The post the thread is about. It is also the "current post" the Post
    /// menu acts on — 05 §9 — until timelines have a selection of their own.
    Q_PROPERTY(QString focusedStatusId READ focusedStatusId NOTIFY countChanged)

public:
    /// 05 §5 — capped at 5 levels; deeper replies collapse behind
    /// "Show N more replies" rather than marching off the right edge.
    static constexpr int kMaxDepth = 5;

    enum Role {
        IdRole = Qt::UserRole + 1,
        AuthorNameRole,
        HandleRole,
        AvatarInitialsRole,
        AvatarHueRole,
        AvatarUrlRole,
        TimeAgoRole,
        ContentStyledRole,
        ContentPlainRole,
        SpoilerTextRole,
        HasContentWarningRole,
        DepthRole,
        IsFocusedRole,
        IsAncestorRole,
        RepliesCountRole,
        ReblogsCountRole,
        FavouritesCountRole,
        FavouritedRole,
        RebloggedRole,
        AttachmentCountRole,
        AttachmentUrlRole,
        AttachmentBlurHashRole,
        AttachmentAspectRole,
    };

    explicit ThreadModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    void setLoading(bool);
    void setError(const QString&);

    /// Builds the rendered order from a /context response plus the focused
    /// status itself.
    void setThread(const models::Status& focused,
                   const QList<models::Status>& ancestors,
                   const QList<models::Status>& descendants);
    void clear();

    [[nodiscard]] int focusedRow() const { return focusedRow_; }
    [[nodiscard]] QString focusedStatusId() const;
    [[nodiscard]] std::optional<models::Status> focusedStatus() const;
    [[nodiscard]] std::optional<models::Status> statusById(const QString& id) const;
    /// As TimelineModel::setInteraction, so a post liked from a list is
    /// liked in the open thread too.
    bool setInteraction(const QString& statusId, TimelineModel::Interaction, bool on);

Q_SIGNALS:
    void countChanged();
    void loadingChanged();

private:
    struct Row {
        models::Status status;
        html::RichText rich;
        QString initials;
        int hue = 0;
        int depth = 0;
        bool focused = false;
        bool ancestor = false;
    };

    Row makeRow(const models::Status&, int depth, bool focused, bool ancestor) const;

    QList<Row> rows_;
    int focusedRow_ = 0;
    bool loading_ = false;
    QString error_;
};

}  // namespace aloha::ui
