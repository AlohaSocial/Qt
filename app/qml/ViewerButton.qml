// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Rectangle {
    id: root
    property string label: ""
    /// A platform icon instead of the label; the label stays its name.
    property string icon: ""
    signal triggered()

    implicitWidth: (root.icon !== "" ? 16 : text.implicitWidth) + Theme.s3
    implicitHeight: 28
    radius: 14
    color: Qt.rgba(0, 0, 0, hover.hovered ? 0.75 : 0.5)
    border.color: Qt.rgba(1, 1, 1, 0.2)

    Accessible.role: Accessible.Button
    Accessible.name: root.label

    Icon {
        anchors.centerIn: parent
        visible: root.icon !== ""
        name: root.icon
        fallback: root.label
        color: "white"
        size: 16
    }
    Text {
        id: text
        anchors.centerIn: parent
        visible: root.icon === ""
        textFormat: Text.PlainText
        text: root.label
        color: "white"
        font.pointSize: Theme.caption
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.triggered() }
    KeyboardPress { onPressed: root.triggered() }
}
