// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// 05 §6 — the count trio under a profile header. Followers and Following are
// destinations; Posts is not, because the list below already is one.
ColumnLayout {
    id: root
    property int value: 0
    property string label: ""
    property bool clickable: false
    signal activated()

    spacing: 0

    Accessible.role: root.clickable ? Accessible.Button : Accessible.StaticText
    Accessible.name: root.value + " " + root.label
    Accessible.onPressAction: if (root.clickable) root.activated()

    Text {
        text: root.value
        color: Theme.label
        font.pointSize: Theme.footnote
        font.bold: true
    }
    Text {
        text: root.label
        color: root.clickable && hover.hovered ? Theme.accent : Theme.tertiaryLabel
        font.pointSize: Theme.caption
        font.underline: root.clickable && hover.hovered
    }

    HoverHandler {
        id: hover
        enabled: root.clickable
        cursorShape: Qt.PointingHandCursor
    }
    TapHandler {
        enabled: root.clickable
        onTapped: root.activated()
    }
}
