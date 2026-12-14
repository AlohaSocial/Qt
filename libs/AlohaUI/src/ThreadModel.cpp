// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ThreadModel.h"

#include <QHash>

#include <algorithm>
#include <optional>

namespace aloha::ui {

// ---- ThreadLayout ------------------------------------------------------------

ThreadLayout::ThreadLayout(const QString& focusedId,
                           const QList<models::Status>& descendants)
{
    const int n = static_cast<int>(descendants.size());
    if (n == 0) {
        return;
    }

    QHash<QString, int> indexById;
    for (int i = 0; i < n; ++i) {
        if (!indexById.contains(descendants.at(i).id)) {
            indexById.insert(descendants.at(i).id, i);
        }
    }

    // Children in the order the server sent them. A reply whose parent is
    // not among the replies — the opened post itself, or one the server left
    // out — starts a branch of its own at the top.
    QHash<int, QList<int>> children;
    QList<int> roots;
    for (int i = 0; i < n; ++i) {
        const models::Status& s = descendants.at(i);
        if (indexById.value(s.id) != i) {
            continue;   // a duplicate
        }
        const QString parent = s.inReplyToId.value_or(QString());
        const auto found = indexById.constFind(parent);
        if (!parent.isEmpty() && parent != focusedId && found != indexById.constEnd()
            && *found != i) {
            children[*found].append(i);
        } else {
            roots.append(i);
        }
    }

    // Depth first, iteratively: a reply chain thousands deep must not
    // overflow the stack. A cycle in what the server sent is broken at the
    // second visit.
    QList<bool> visited(n, false);
    QList<std::pair<int, int>> order;   // (index, depth)
    QHash<int, int> drawnParent;
    order.reserve(n);
    const auto walk = [&](const QList<int>& starts) {
        struct Frame { int index; int depth; int parent; };
        QList<Frame> stack;
        for (auto it = starts.crbegin(); it != starts.crend(); ++it) {
            stack.append({*it, 1, -1});
        }
        while (!stack.isEmpty()) {
            const Frame f = stack.takeLast();
            if (visited.at(f.index)) {
                continue;
            }
            visited[f.index] = true;
            order.append({f.index, f.depth});
            if (f.parent >= 0) {
                drawnParent.insert(f.index, f.parent);
            }
            const QList<int> kids = children.value(f.index);
            for (auto it = kids.crbegin(); it != kids.crend(); ++it) {
                stack.append({*it, f.depth + 1, f.index});
            }
        }
    };
    walk(roots);
    // Replies only reachable through a cycle still show, each starting a
    // branch, rather than vanishing from the conversation.
    for (int i = 0; i < n; ++i) {
        if (!visited.at(i) && indexById.value(descendants.at(i).id) == i) {
            walk({i});
        }
    }

    // Subtree sizes, so a fold knows how many it hides. Every reply comes
    // after its parent in `order`, so walking it backwards adds each subtree
    // into its parent exactly once.
    QList<int> subtree(n, 1);
    for (auto it = order.crbegin(); it != order.crend(); ++it) {
        const auto parent = drawnParent.constFind(it->first);
        if (parent != drawnParent.constEnd()) {
            subtree[*parent] += subtree.at(it->first);
        }
    }

    // Folds. A reply at the deepest indent folds away everything below it;
    // a top-level branch longer than kLongBranch shows its first
    // kBranchPreview replies and folds the rest. Both hide a contiguous run
    // of the depth-first order.
    struct Active { QString key; int end; };
    QList<Active> active;
    struct Branch { QString anchor; int position; int size; };
    std::optional<Branch> branch;
    int position = 0;
    for (const auto& [index, depth] : order) {
        active.removeIf([position](const Active& a) { return a.end <= position; });
        const models::Status& s = descendants.at(index);

        if (depth == 1) {
            const int size = subtree.at(index) - 1;
            branch = size > kLongBranch ? std::optional<Branch>(Branch{s.id, position, size})
                                        : std::nullopt;
        }
        if (branch && position == branch->position + kBranchPreview + 1) {
            const int hidden = branch->size - kBranchPreview;
            const QString key = QStringLiteral("branch-") + branch->anchor;
            folds_.insert(key, hidden);
            active.append({key, position + hidden});
        }

        Entry entry;
        entry.index = index;
        entry.depth = depth;
        for (const Active& a : std::as_const(active)) {
            entry.foldedBy.append(a.key);
        }
        entries_.append(entry);

        if (depth - 1 == kMaxIndent && subtree.at(index) > 1) {
            const int hidden = subtree.at(index) - 1;
            const QString key = QStringLiteral("deep-") + s.id;
            folds_.insert(key, hidden);
            active.append({key, position + 1 + hidden});
        }
        ++position;
    }
}

QList<ThreadLayout::Item> ThreadLayout::rows(const QSet<QString>& expanded,
                                             const QSet<int>& removed) const
{
    QList<Item> out;
    out.reserve(entries_.size());
    QSet<QString> announced;
    for (const Entry& entry : entries_) {
        // The outermost closed fold is the one that shows; one inside it is
        // announced only once that one opens.
        QString closed;
        for (const QString& key : entry.foldedBy) {
            if (!expanded.contains(key)) {
                closed = key;
                break;
            }
        }
        if (!closed.isEmpty()) {
            if (!announced.contains(closed)) {
                announced.insert(closed);
                Item fold;
                fold.fold = true;
                fold.key = closed;
                fold.count = folds_.value(closed);
                out.append(fold);
            }
            continue;
        }
        if (removed.contains(entry.index)) {
            continue;
        }
        Item reply;
        reply.index = entry.index;
        reply.depth = entry.depth;
        out.append(reply);
    }
    return out;
}

// ---- ThreadModel -------------------------------------------------------------

ThreadModel::ThreadModel(QObject* parent) : TimelineModel(parent)
{
    setFilterContext(models::FilterContext::Thread);
}

QHash<int, QByteArray> ThreadModel::roleNames() const
{
    QHash<int, QByteArray> names = TimelineModel::roleNames();
    names.insert(DepthRole, "depth");
    names.insert(IndentRole, "indent");
    names.insert(IsFocusedRole, "isFocused");
    names.insert(IsAncestorRole, "isAncestor");
    names.insert(FoldsRole, "folds");
    return names;
}

QVariant ThreadModel::data(const QModelIndex& index, int role) const
{
    if (role < DepthRole) {
        return TimelineModel::data(index, role);
    }
    if (index.row() < 0 || index.row() >= meta_.size()) {
        return {};
    }
    const Meta& m = meta_.at(index.row());
    switch (role) {
    case DepthRole:      return std::min(m.depth, kMaxDepth);
    case IndentRole:     return ThreadLayout::indentFor(m.depth);
    case IsFocusedRole:  return m.focused;
    case IsAncestorRole: return m.ancestor;
    case FoldsRole:      return m.folds;
    default:             return {};
    }
}

void ThreadModel::visibleReplies(QList<int>& entries, QList<int>& depths,
                                 QHash<int, QVariantList>& foldsAfter) const
{
    int last = -1;   // the focused post, until a reply is drawn
    for (const ThreadLayout::Item& item : layout_.rows(expanded_, removed_)) {
        if (item.fold) {
            foldsAfter[last].append(QVariantMap{{QStringLiteral("key"), item.key},
                                                {QStringLiteral("count"), item.count}});
            continue;
        }
        entries.append(item.index);
        depths.append(item.depth);
        last = item.index;
    }
}

void ThreadModel::setThread(const models::Status& focused,
                            const QList<models::Status>& ancestors,
                            const QList<models::Status>& descendants)
{
    const QString id = focused.displayed().id;
    if (id != focusId_) {
        expanded_.clear();
    }
    focusId_ = id;
    removed_.clear();
    descendants_ = descendants;
    layout_ = ThreadLayout(id, descendants_);

    QList<int> entries;
    QList<int> depths;
    QHash<int, QVariantList> foldsAfter;
    visibleReplies(entries, depths, foldsAfter);

    QList<models::Status> list;
    QList<Meta> meta;
    list.reserve(ancestors.size() + entries.size() + 1);
    // Ancestors arrive oldest-first and are rendered flat: the chain above a
    // post is a chain, not a tree.
    for (const models::Status& a : ancestors) {
        list.append(a);
        Meta m;
        m.ancestor = true;
        meta.append(m);
    }
    list.append(focused);
    Meta focus;
    focus.focused = true;
    focus.folds = foldsAfter.value(-1);
    meta.append(focus);
    for (qsizetype i = 0; i < entries.size(); ++i) {
        list.append(descendants_.at(entries.at(i)));
        Meta m;
        m.entry = entries.at(i);
        m.depth = depths.at(i);
        m.folds = foldsAfter.value(entries.at(i));
        meta.append(m);
    }
    meta_ = std::move(meta);
    focusedRow_ = static_cast<int>(ancestors.size());
    setStatuses(std::move(list));
}

void ThreadModel::expandFold(const QString& key)
{
    if (key.isEmpty() || expanded_.contains(key)) {
        return;
    }
    expanded_.insert(key);

    QList<int> entries;
    QList<int> depths;
    QHash<int, QVariantList> foldsAfter;
    visibleReplies(entries, depths, foldsAfter);

    // What is on screen is a subsequence of the new order: walk both and
    // insert each run of newly opened replies where it belongs.
    int row = focusedRow_ + 1;
    qsizetype j = 0;
    const auto onScreen = [this, &row](int entry) {
        return row < meta_.size() && meta_.at(row).entry == entry;
    };
    while (j < entries.size()) {
        if (onScreen(entries.at(j))) {
            ++row;
            ++j;
            continue;
        }
        const qsizetype start = j;
        while (j < entries.size() && !onScreen(entries.at(j))) {
            ++j;
        }
        QList<models::Status> run;
        for (qsizetype k = start; k < j; ++k) {
            run.append(descendants_.at(entries.at(k)));
            Meta m;
            m.entry = entries.at(k);
            m.depth = depths.at(k);
            m.folds = foldsAfter.value(entries.at(k));
            meta_.insert(row + static_cast<int>(k - start), m);
        }
        insertStatuses(row, run);
        row += static_cast<int>(j - start);
    }

    // Every row's folds, now that one has opened.
    for (int i = 0; i < meta_.size(); ++i) {
        Meta& m = meta_[i];
        const QVariantList folds = m.focused ? foldsAfter.value(-1)
                                 : m.entry >= 0 ? foldsAfter.value(m.entry)
                                                : QVariantList{};
        if (folds != m.folds) {
            m.folds = folds;
            const QModelIndex idx = index(i);
            Q_EMIT dataChanged(idx, idx, {FoldsRole});
        }
    }
}

void ThreadModel::aboutToRemoveRow(int row)
{
    if (row < 0 || row >= meta_.size()) {
        return;
    }
    if (meta_.at(row).entry >= 0) {
        // Kept out of any fold opened later, too.
        removed_.insert(meta_.at(row).entry);
    }
    meta_.removeAt(row);
    if (row < focusedRow_) {
        --focusedRow_;
    }
}

QString ThreadModel::focusedStatusId() const
{
    if (focusedRow_ < 0 || focusedRow_ >= meta_.size() || !meta_.at(focusedRow_).focused) {
        return {};
    }
    return statusIdAt(focusedRow_);
}

std::optional<models::Status> ThreadModel::focusedStatus() const
{
    const QString id = focusedStatusId();
    return id.isEmpty() ? std::nullopt : statusById(id);
}

void ThreadModel::clear()
{
    meta_.clear();
    descendants_.clear();
    layout_ = ThreadLayout();
    expanded_.clear();
    removed_.clear();
    focusId_.clear();
    focusedRow_ = 0;
    setStatuses({});
}

void ThreadModel::setLoading(bool value)
{
    if (loading_ == value) {
        return;
    }
    loading_ = value;
    if (value) {
        error_.clear();
    }
    Q_EMIT loadingChanged();
}

void ThreadModel::setError(const QString& message)
{
    error_ = message;
    loading_ = false;
    Q_EMIT loadingChanged();
}

}  // namespace aloha::ui
