// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §4 / §9 — "The list is generated from one table, so a shortcut cannot be
// documented without existing or exist undocumented." This is that table. The
// menu bar, the shortcut overlay and Settings → About all read it.

#include <QKeySequence>
#include <QList>
#include <QString>

namespace aloha::platform {

struct ActionSpec {
    QString id;        // "post.favourite"
    QString menu;      // "View" — empty for list-focus keys with no menu home
    QString title;
    QKeySequence shortcut;
    /// Keys that fire only while the timeline has focus, so a letter typed
    /// into the search field or the composer is a letter — 05 §4.
    QString listKey;
    bool separatorBefore = false;
    /// The feature behind it is not built yet. A hidden item is not shown
    /// in any menu and has no shortcut: a control that does nothing is worse
    /// than one that is not there. The table keeps it so the gap stays
    /// visible here, with the gap that brings it back named beside it.
    bool hidden = false;
};

class ActionTable {
public:
    [[nodiscard]] static const QList<ActionSpec>& all();
    /// The specs a menu actually shows: all() without the hidden ones.
    [[nodiscard]] static QList<ActionSpec> visible();
    [[nodiscard]] static QStringList menus();
    /// A menu's name as shown, in the person's language (menus() are keys).
    [[nodiscard]] static QString menuTitle(const QString& menu);
    /// The visible specs of one menu, in order.
    [[nodiscard]] static QList<ActionSpec> forMenu(const QString& menu);
};

}  // namespace aloha::platform
