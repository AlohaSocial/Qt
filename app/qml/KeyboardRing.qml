// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// G109 — the ring around whatever the keyboard is on. Put one last inside a
// row, a tile or a link that is reached with Tab; a click does not show it.
Rectangle {
    /// Outside the item's own edge, for items as tight as a word.
    property int outset: 0
    anchors { fill: parent; margins: -outset }
    visible: parent !== null && parent.activeFocus
    z: 1
    radius: Theme.radius
    color: "transparent"
    border.width: 2
    border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
}
