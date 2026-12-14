// SPDX-License-Identifier: MIT
import QtQuick

Rectangle {
    id: root
    property string label: ""
    signal triggered()

    implicitWidth: text.implicitWidth + Theme.s3
    implicitHeight: 28
    radius: 14
    color: Qt.rgba(0, 0, 0, hover.hovered ? 0.75 : 0.5)
    border.color: Qt.rgba(1, 1, 1, 0.2)

    Accessible.role: Accessible.Button
    Accessible.name: root.label
    Accessible.onPressAction: root.triggered()

    Text {
        id: text
        anchors.centerIn: parent
        text: root.label
        color: "white"
        font.pointSize: Theme.caption
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.triggered() }
}
