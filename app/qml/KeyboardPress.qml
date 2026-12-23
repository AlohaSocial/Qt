// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// G109 — makes the item it sits in work without a pointer: Tab reaches it, a
// ring shows it, Space, Return and a screen reader's "press" press it, and a
// list scrolls to it. The item keeps its own TapHandler, role and name.
//
//     Rectangle {
//         Accessible.role: Accessible.Button
//         Accessible.name: row.title
//         TapHandler { onTapped: row.open() }
//         KeyboardPress { onPressed: row.open() }
//     }
Item {
    id: root
    signal pressed()
    /// Clicks press it too, instead of a TapHandler of the item's own. Needed
    /// for a Text in a list: it lets the click through to the list below,
    /// which takes it away from a handler that keeps it from the row.
    property bool clicks: false
    /// Up and Down in a column of them: -1 and 1. Taken only when `arrows`.
    property bool arrows: false
    signal moved(int by)
    /// The menu key, or Shift+F10: what a right-click opens. Taken only
    /// when `hasMenu`.
    property bool hasMenu: false
    signal menuRequested()
    /// The ring's shape; it follows the item's own corners.
    property real radius: parent && parent.radius !== undefined ? parent.radius : Theme.radius
    /// Room around the ring, for items as tight as a word.
    property int outset: root.parent instanceof Text ? 3 : 0

    anchors.fill: parent
    z: 5

    Component.onCompleted: {
        if (!root.parent) return
        root.parent.activeFocusOnTab = Qt.binding(() => root.enabled)
        root.parent.Accessible.focusable = true
        root.parent.Accessible.pressAction.connect(() => { if (root.enabled) root.pressed() })
        root.parent.Keys.forwardTo = [root]
    }
    Keys.onPressed: (event) => {
        const key = event.key
        if (root.hasMenu && (key === Qt.Key_Menu || (key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)))) {
            root.menuRequested()
            event.accepted = true
            return
        }
        if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier)) return
        if (key === Qt.Key_Space || key === Qt.Key_Return || key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) root.pressed()
        } else if (root.arrows && (key === Qt.Key_Down || key === Qt.Key_Up)) {
            root.moved(key === Qt.Key_Down ? 1 : -1)
        } else {
            return
        }
        event.accepted = true
    }

    TapHandler {
        enabled: root.clicks
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: root.pressed()
    }

    readonly property bool active: root.parent !== null && root.parent.activeFocus
    // Not at once: a list that scrolls may take the item for another post,
    // and the focus with it, while it is still being given.
    onActiveChanged: if (root.active) Qt.callLater(root.reveal)
    /// Brings the item into view, in whatever list or page scrolls it.
    function reveal() {
        if (!root.active) return
        for (let p = root.parent.parent; p; p = p.parent) {
            if (!(p instanceof Flickable) || p.contentHeight <= p.height) continue
            const top = root.mapToItem(p, 0, 0).y
            if (top < 0) p.contentY += top
            else if (top + root.height > p.height)
                p.contentY += Math.min(top, top + root.height - p.height)
            return
        }
    }

    Rectangle {
        anchors { fill: parent; margins: -root.outset }
        visible: root.active
        radius: root.radius
        color: "transparent"
        border.width: 2
        border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
    }
}
