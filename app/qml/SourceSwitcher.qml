// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G12 — whose posts a feed shows: My Feed, Local, Global. A small segmented
// control, as the web app pins above the feed and Apple puts in the Mac
// toolbar. Each segment says what it is in its tooltip, in the words of the
// web app's "About this feed".
Row {
    id: root
    /// [{key, name, description}]
    required property var choices
    required property string current
    signal chosen(string key)

    spacing: 0
    visible: root.choices.length > 1
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Which posts to show")

    Repeater {
        model: root.choices
        delegate: Rectangle {
            id: segment
            required property var modelData
            required property int index
            readonly property bool selected: segment.modelData.key === root.current
            width: label.implicitWidth + Theme.s4
            height: 24
            radius: 6
            color: segment.selected ? Theme.accentMuted
                 : hover.hovered ? Theme.surfaceRaised : "transparent"
            border.width: segment.selected ? 0 : 1
            border.color: Theme.separator

            Text {
                id: label
                anchors.centerIn: parent
                text: segment.modelData.name
                color: segment.selected ? Theme.accent : Theme.secondaryLabel
                font.pointSize: Theme.footnote
                font.weight: segment.selected ? Font.DemiBold : Font.Normal
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.chosen(segment.modelData.key) }
            ToolTip.visible: hover.hovered
            ToolTip.delay: 600
            ToolTip.text: segment.modelData.description

            Accessible.role: Accessible.PageTab
            Accessible.name: segment.modelData.name
            Accessible.description: segment.modelData.description
            Accessible.checked: segment.selected
            Accessible.onPressAction: root.chosen(segment.modelData.key)
        }
    }
}
