// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

Item {
    id: root
    property string glyph: ""
    property string icon: ""
    property string label: ""
    property bool   active: false
    property color  activeColor: "white"
    property string description: ""
    signal triggered()

    implicitWidth: 44
    implicitHeight: column.implicitHeight

    Accessible.role: Accessible.Button
    Accessible.name: root.description

    ColumnLayout {
        id: column
        anchors.centerIn: parent
        spacing: 2
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            width: 40; height: 40; radius: 20
            color: Qt.rgba(0, 0, 0, hover.hovered ? 0.6 : 0.42)
            border.color: Qt.rgba(1, 1, 1, 0.18)
            Icon {
                anchors.centerIn: parent
                name: root.icon
                fallback: root.glyph
                color: root.active ? root.activeColor : "white"
                size: 18
            }
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            visible: root.label.length > 0
            textFormat: Text.PlainText
            text: root.label
            color: "white"
            font.pointSize: Theme.caption
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.triggered() }
    KeyboardPress { onPressed: root.triggered() }
}
