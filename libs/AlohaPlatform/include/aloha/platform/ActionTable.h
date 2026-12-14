// SPDX-License-Identifier: MIT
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
};

class ActionTable {
public:
    [[nodiscard]] static const QList<ActionSpec>& all();
    [[nodiscard]] static QStringList menus();
    [[nodiscard]] static QList<ActionSpec> forMenu(const QString& menu);
};

}  // namespace aloha::platform
