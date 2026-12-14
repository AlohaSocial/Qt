// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import AlohaStyle

// The ground of a menu, popover or dialog: libadwaita's 12 px rounded
// popover, Breeze's 5 px framed one, with a soft shadow drawn from plain
// rectangles (no shader: the software renderer must draw it too).
Item {
    id: frame
    required property var colors
    property real radius: Look.popupRadius
    property color fill: Look.dark ? Qt.lighter(frame.colors.window, 1.25) : frame.colors.base

    Repeater {
        model: 4
        Rectangle {
            required property int index
            anchors.fill: parent
            anchors.margins: -(index + 1)
            anchors.topMargin: -(index + 1) + 2
            anchors.bottomMargin: -(index + 1) - 2
            radius: frame.radius + index + 1
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, (Look.dark ? 0.16 : 0.06) / (index + 1))
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: frame.radius
        color: frame.fill
        border.width: 1
        border.color: Look.dark ? Qt.rgba(1, 1, 1, 0.08)
                                : Look.breeze ? Look.alpha(frame.colors.windowText, 0.2)
                                              : Qt.rgba(0, 0, 0, 0.1)
    }
}
