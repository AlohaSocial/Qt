// SPDX-License-Identifier: MIT
import QtQuick

// 05 §4 — counts are hidden when zero. The whole action row is one
// accessibility group with per-action actions.
Item {
    id: root
    property string glyph: ""
    property string count: ""
    property bool   active: false
    property color  activeColor: Theme.accent
    property string description: ""
    signal triggered()

    implicitHeight: 28
    implicitWidth: row.implicitWidth + Theme.s3

    Accessible.role: Accessible.Button
    Accessible.name: root.description
    Accessible.onPressAction: root.triggered()

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: hover.hovered ? Theme.surfaceRaised : "transparent"
        Behavior on color { enabled: !Theme.reduceMotion
                            ColorAnimation { duration: Theme.fast } }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.s1
        Text {
            text: root.glyph
            color: root.active ? root.activeColor : Theme.tertiaryLabel
            font.pointSize: Theme.footnote
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: root.count
            visible: root.count.length > 0
            color: root.active ? root.activeColor : Theme.secondaryLabel
            font.pointSize: Theme.caption
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.triggered() }
}
