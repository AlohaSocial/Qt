.pragma library
.import QtQuick as Quick
// SPDX-License-Identifier: GPL-3.0-or-later
// G02 — the keys of a list of posts, the same in every list: J/K (or the
// arrows) move the selection, O or Return opens the post, L likes, B
// boosts, R replies, D bookmarks, X shows what a content warning covers. Returns true when the key was a list key.

function handle(view, event, app) {
    const key = event.key
    // Shift+F10 is the other context-menu key (Windows, GNOME, KDE).
    if (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)) {
        const current = view.currentItem
        if (current && current.openMenu) { current.openMenu(false); return true }
        return false
    }
    if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier)) {
        return false
    }
    if (key === Qt.Key_J || key === Qt.Key_Down) {
        step(view, +1)
        select(view, app)
        return true
    }
    if (key === Qt.Key_K || key === Qt.Key_Up) {
        step(view, -1)
        select(view, app)
        return true
    }
    if (key === Qt.Key_Home) {
        view.currentIndex = 0
        view.positionViewAtBeginning()
        select(view, app)
        return true
    }
    const item = view.currentItem
    const id = item && item.statusId !== undefined ? item.statusId : ""
    if (id.length === 0) {
        return false
    }
    switch (key) {
    case Qt.Key_O:
    case Qt.Key_Return:
    case Qt.Key_Enter:
        app.openThread(id); return true
    case Qt.Key_L: app.toggleFavourite(id); return true
    case Qt.Key_B: app.toggleBoost(id); return true
    case Qt.Key_R: app.reply(id); return true
    case Qt.Key_D: app.toggleBookmark(id); return true
    case Qt.Key_X:
        if (!item.hasContentWarning) return false
        item.cwToggled = !item.cwToggled
        return true
    // The context menu key, as a right-click would.
    case Qt.Key_Menu: if (item.openMenu) item.openMenu(false); return true
    // G41 — Quick Look.
    case Qt.Key_Space: app.peek(id); return true
    }
    return false
}

// The Post menu acts on the row the keys are on.
function select(view, app) {
    const item = view.currentItem
    app.selectPost(item && item.statusId !== undefined ? item.statusId : "")
}

// Skips rows that are not posts (gap rows) and posts a filter hides.
function step(view, direction) {
    let index = view.currentIndex < 0 ? (direction > 0 ? -1 : view.count) : view.currentIndex
    for (let tries = 0; tries < view.count; ++tries) {
        index += direction
        if (index < 0 || index >= view.count) {
            return
        }
        view.currentIndex = index
        const item = view.currentItem
        if (item && item.statusId !== undefined && item.statusId.length > 0 && item.visible) {
            view.positionViewAtIndex(index, Quick.ListView.Contain)
            return
        }
    }
}
