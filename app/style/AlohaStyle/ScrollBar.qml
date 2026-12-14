// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

// Overlay scroll bars: libadwaita's thin slider that widens under the
// pointer, Breeze's rounded slider in a faint groove.
T.ScrollBar {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: 2
    visible: control.policy !== T.ScrollBar.AlwaysOff
    minimumSize: orientation === Qt.Horizontal ? height / width : width / height

    readonly property bool wide: control.hovered || control.pressed

    contentItem: Rectangle {
        implicitWidth: control.interactive ? 8 : 3
        implicitHeight: control.interactive ? 8 : 3
        radius: Math.min(width, height) / 2
        color: Look.alpha(control.palette.windowText,
                          control.pressed ? 0.6 : control.wide ? 0.45 : 0.3)
        opacity: control.policy === T.ScrollBar.AlwaysOn || (control.active && control.size < 1.0) ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 250 } }
        // Thin until the pointer is near, as libadwaita draws it.
        transform: Scale {
            origin.x: control.orientation === Qt.Vertical ? 8 : 0
            origin.y: control.orientation === Qt.Vertical ? 0 : 8
            xScale: control.orientation === Qt.Vertical && !control.wide ? 0.45 : 1
            yScale: control.orientation === Qt.Horizontal && !control.wide ? 0.45 : 1
        }
    }
    background: Rectangle {
        implicitWidth: control.interactive ? 12 : 5
        implicitHeight: control.interactive ? 12 : 5
        color: Look.alpha(control.palette.windowText, 0.05)
        opacity: control.wide && control.size < 1.0 ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
}
