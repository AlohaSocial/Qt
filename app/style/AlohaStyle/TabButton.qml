// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

T.TabButton {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: 6
    horizontalPadding: 12
    spacing: 6
    icon.width: 16
    icon.height: 16
    icon.color: control.palette.windowText
    font.weight: control.checked && Look.adwaita ? Font.DemiBold : Font.Normal

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.palette.windowText
        opacity: control.checked || control.hovered ? 1 : 0.75
    }
    background: Rectangle {
        implicitHeight: Look.adwaita ? 28 : 32
        radius: Look.adwaita ? 6 : 0
        color: Look.adwaita
               ? (control.checked ? (Look.dark ? Qt.rgba(1, 1, 1, 0.15) : "#ffffff")
                  : control.hovered ? Look.alpha(control.palette.windowText, 0.07) : "transparent")
               : (control.hovered && !control.checked ? Look.alpha(control.palette.highlight, 0.1)
                                                      : "transparent")
        // Breeze marks the current tab with a highlight bar along its foot.
        Rectangle {
            visible: Look.breeze && control.checked
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 2
            color: control.palette.highlight
        }
        FocusRing { control: control; controlRadius: parent.radius }
    }
}
