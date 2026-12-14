// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

T.MenuBarItem {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: 4
    horizontalPadding: 10
    contentItem: IconLabel {
        text: control.text
        font: control.font
        color: Look.breeze && (control.highlighted || control.down)
               ? control.palette.highlightedText : control.palette.windowText
        icon: control.icon
        display: control.display
        mirrored: control.mirrored
    }
    background: Rectangle {
        implicitHeight: 26
        radius: Look.itemRadius
        color: !(control.highlighted || control.down) ? "transparent"
             : Look.breeze ? control.palette.highlight
             : Look.alpha(control.palette.windowText, 0.1)
    }
}
