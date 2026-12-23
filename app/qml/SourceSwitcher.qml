// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G12 — whose posts a feed shows: My Feed, Local, Global. A small segmented
// control, as the web app pins above the feed and Apple puts in the Mac
// toolbar. Each segment says what it is in its tooltip, in the words of the
// web app's "About this feed".
//
// 05 §2 — a chrome component, drawn as each platform draws a view switcher:
// WinUI's SelectorBar (text with an accent pill under the selected item),
// libadwaita's toggle group (a raised segment in a tinted trough), Breeze's
// linked buttons (the checked one highlight-framed), and the pill segments
// the Mac look has always had.
Item {
    id: root
    /// [{key, name, description}]
    required property var choices
    required property string current
    signal chosen(string key)

    visible: root.choices.length > 1
    implicitWidth: row.implicitWidth + row.x * 2
    implicitHeight: Theme.fluent ? 32 : Theme.adwaita ? 34 : Theme.breeze ? 30 : 24
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Which posts to show")

    // The trough libadwaita and Breeze put the segments in.
    Rectangle {
        anchors.fill: parent
        visible: Theme.adwaita || Theme.breeze
        radius: Theme.adwaita ? 9 : 5
        color: Theme.adwaita ? Theme.controlFill : "transparent"
        border.width: Theme.breeze ? 1 : 0
        border.color: Theme.separator
    }

    // Pinned feeds add up: where they do not fit, they scroll, and the
    // chosen one is brought into view.
    Flickable {
        id: strip
        anchors.fill: parent
        contentWidth: root.implicitWidth
        contentHeight: height
        clip: contentWidth > width
        interactive: contentWidth > width
        boundsBehavior: Flickable.StopAtBounds
        function reveal(segment) {
            const at = row.x + segment.x
            if (at < contentX) contentX = Math.max(0, at - row.x)
            else if (at + segment.width > contentX + width) contentX = at + segment.width + row.x - width
        }

    Row {
        id: row
        x: Theme.adwaita ? 3 : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.fluent ? Theme.s1 : 0

    Repeater {
        model: root.choices
        delegate: Rectangle {
            id: segment
            required property var modelData
            required property int index
            readonly property bool selected: segment.modelData.key === root.current
            onSelectedChanged: if (segment.selected) strip.reveal(segment)
            width: label.implicitWidth + (Theme.fluent ? Theme.s3 * 2 : Theme.adwaita ? 24 : Theme.s4)
            height: Theme.adwaita ? root.height - 6 : root.height
            radius: Theme.adwaita ? 6 : Theme.fluent ? 4 : Theme.breeze ? 4 : 6
            color: Theme.fluent ? (hover.hovered ? Theme.controlFillHover : "transparent")
                 : Theme.adwaita ? (segment.selected ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.15) : "#ffffff")
                                    : hover.hovered ? Theme.controlFill : "transparent")
                 : Theme.breeze ? (segment.selected ? Theme.sidebarSelected
                                   : hover.hovered ? Theme.sidebarHover : "transparent")
                 : segment.selected ? Theme.accentMuted
                 : hover.hovered ? Theme.surfaceRaised : "transparent"
            border.width: Theme.breeze ? (segment.selected || hover.hovered ? 1 : 0)
                        : Theme.fluent || Theme.adwaita ? 0
                        : segment.selected ? 0 : 1
            border.color: Theme.breeze ? (segment.selected ? Theme.sidebarSelectionBorder
                                                           : Theme.sidebarHoverBorder)
                                       : Theme.separator

            // libadwaita lifts the selected segment off the trough.
            Rectangle {
                visible: Theme.adwaita && segment.selected && !Theme.dark
                anchors { fill: parent; topMargin: 1; bottomMargin: -1 }
                z: -1
                radius: parent.radius
                color: Qt.rgba(0, 0, 0, 0.08)
            }
            // WinUI's selection pill, under the selected item's text.
            Rectangle {
                visible: Theme.fluent && segment.selected
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom
                          bottomMargin: 1 }
                width: 16
                height: 3
                radius: 1.5
                color: Theme.accent
            }

            Text {
                id: label
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: segment.modelData.name
                color: Theme.fluent || Theme.adwaita || Theme.breeze
                       ? (segment.selected ? Theme.label : Theme.secondaryLabel)
                       : segment.selected ? Theme.accent : Theme.secondaryLabel
                font.pointSize: Theme.footnote
                font.weight: segment.selected && !Theme.breeze ? Font.DemiBold : Font.Normal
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
            Accessible.focusable: true
            activeFocusOnTab: true
            onActiveFocusChanged: if (segment.activeFocus) strip.reveal(segment)
            Keys.onSpacePressed: root.chosen(segment.modelData.key)
            Keys.onReturnPressed: root.chosen(segment.modelData.key)
            Keys.onEnterPressed: root.chosen(segment.modelData.key)
            KeyboardRing { radius: segment.radius }
        }
    }
    }
    }
}
