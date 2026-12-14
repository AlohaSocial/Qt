// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §5 — ancestors above, the focused status enlarged in the middle,
// descendants below as an indented tree. Indentation is capped at 5 levels
// with a thread line; deeper replies, and the tail of a long branch, fold
// behind "Show N more replies".
//
// G30 — the thread is a TimelineModel: every role a row in Home has, a row
// here has too, so the thread draws with the same StatusRow and every post
// action, link, poll and translation reaches it through the session's one
// list of models.

#include "aloha/models/Status.h"
#include "aloha/ui/TimelineModel.h"

#include <QHash>
#include <QSet>
#include <QVariantList>

namespace aloha::ui {

/// The shape of the replies under an opened post, worked out once per
/// context rather than once per row — the Apple app's ThreadLayout, which
/// this follows: replies laid out depth first under the post they answer,
/// whatever order the server sent them in, so a branch is one contiguous
/// run of rows and can fold away behind a single "Show N more replies".
class ThreadLayout {
public:
    /// Indentation stops here; anything deeper reads as a flat list.
    static constexpr int kMaxIndent = 5;
    /// A top-level branch longer than this shows its first few replies and
    /// folds the rest.
    static constexpr int kLongBranch = 8;
    static constexpr int kBranchPreview = 3;

    struct Item {
        bool    fold = false;   // a "Show N more replies" row
        int     index = -1;     // into the descendants, for a reply
        int     depth = 0;      // 1 for a direct reply to the opened post
        QString key;            // for a fold
        int     count = 0;      // replies a fold hides
    };

    ThreadLayout() = default;
    ThreadLayout(const QString& focusedId, const QList<models::Status>& descendants);

    /// The rows to draw with these folds opened, skipping the replies whose
    /// index is in `removed`.
    [[nodiscard]] QList<Item> rows(const QSet<QString>& expanded,
                                   const QSet<int>& removed = {}) const;
    [[nodiscard]] int replyCount() const { return static_cast<int>(entries_.size()); }

    [[nodiscard]] static int indentFor(int depth)
    {
        return std::min(std::max(depth - 1, 0), kMaxIndent);
    }

private:
    struct Entry {
        int index = 0;
        int depth = 0;
        QStringList foldedBy;   // outermost first
    };
    QList<Entry> entries_;
    QHash<QString, int> folds_;   // key → replies hidden
};

class ThreadModel : public TimelineModel {
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY loadingChanged)
    Q_PROPERTY(int focusedRow READ focusedRow NOTIFY countChanged)
    /// The post the thread is about. It is also the "current post" the Post
    /// menu acts on — 05 §9 — until timelines have a selection of their own.
    Q_PROPERTY(QString focusedStatusId READ focusedStatusId NOTIFY countChanged)

public:
    /// 05 §5 — the reply depth reported to a row is capped here.
    static constexpr int kMaxDepth = ThreadLayout::kMaxIndent;

    enum ThreadRole {
        /// Depth below the opened post, capped at kMaxDepth: 1 for a direct
        /// reply, 0 for the opened post and its ancestors.
        DepthRole = LinksRole + 100,
        /// How far a row is indented: a direct reply sits flush.
        IndentRole,
        IsFocusedRole,
        IsAncestorRole,
        /// The folds that follow this row: [{key, count}].
        FoldsRole,
    };

    explicit ThreadModel(QObject* parent = nullptr);

    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    void setLoading(bool);
    void setError(const QString&);

    /// Builds the rendered order from a /context response plus the focused
    /// status itself. Folds opened for the same post stay open, so a reload
    /// after a reply does not close what the reader opened.
    void setThread(const models::Status& focused,
                   const QList<models::Status>& ancestors,
                   const QList<models::Status>& descendants);
    void clear();
    /// "Show N more replies": inserts the folded replies in place, without
    /// a reset, so the list does not jump.
    Q_INVOKABLE void expandFold(const QString& key);

    [[nodiscard]] int focusedRow() const { return focusedRow_; }
    [[nodiscard]] QString focusedStatusId() const;
    [[nodiscard]] std::optional<models::Status> focusedStatus() const;

Q_SIGNALS:
    void loadingChanged();

protected:
    void aboutToRemoveRow(int row) override;

private:
    struct Meta {
        int  entry = -1;     // descendant index, -1 for an ancestor or the focus
        int  depth = 0;
        bool focused = false;
        bool ancestor = false;
        QVariantList folds;
    };

    /// The descendants the layout draws now, in order, with their depths;
    /// and the folds after each (keyed by descendant index, -1 for the
    /// focused post).
    void visibleReplies(QList<int>& entries, QList<int>& depths,
                        QHash<int, QVariantList>& foldsAfter) const;
    void refreshFolds();

    QList<Meta> meta_;
    QList<models::Status> descendants_;
    ThreadLayout layout_;
    QSet<QString> expanded_;
    QSet<int> removed_;
    QString focusId_;
    int focusedRow_ = 0;
    bool loading_ = false;
    QString error_;
};

}  // namespace aloha::ui
