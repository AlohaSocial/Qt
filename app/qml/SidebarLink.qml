// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// A sidebar entry that is a destination rather than a mode: Bookmarks,
// Favourites, Settings. Same metrics as a mode row so the column reads as one
// list, but it does not take the selection.
Rectangle {
    id: root
    property string icon: ""
    property string glyph: ""
    property string label: ""
    signal activated()

    Layout.leftMargin: Theme.s1
    Layout.rightMargin: Theme.s1
    implicitHeight: Theme.sidebarRowHeight
    radius: Theme.sidebarRowRadius
    color: hover.hovered ? Theme.sidebarHover : "transparent"
    border.width: Theme.breeze && hover.hovered ? 1 : 0
    border.color: Theme.sidebarHoverBorder

    Accessible.role: Accessible.Button
    Accessible.name: root.label

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.activated() }
    KeyboardPress { onPressed: root.activated() }

    RowLayout {
        anchors { fill: parent; leftMargin: Theme.s2; rightMargin: Theme.s2 }
        spacing: Theme.s2
        Icon {
            name: root.icon
            fallback: root.glyph
            size: 16
            color: Theme.adwaita || Theme.fluent ? Theme.label : Theme.secondaryLabel
        }
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.label
            color: Theme.label
            font.pointSize: Theme.footnote
            elide: Text.ElideRight
        }
    }
}
