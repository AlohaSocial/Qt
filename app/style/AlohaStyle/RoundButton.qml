// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

// libadwaita's .circular button.
T.RoundButton {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: Look.padding
    icon.width: 16
    icon.height: 16
    icon.color: control.highlighted ? control.palette.highlightedText : control.palette.buttonText

    contentItem: IconLabel {
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.icon.color
    }
    background: Rectangle {
        implicitWidth: Look.controlHeight
        implicitHeight: Look.controlHeight
        radius: control.radius
        opacity: control.enabled ? 1 : 0.5
        color: control.highlighted ? control.palette.accent
             : control.flat && !control.hovered ? "transparent" : Look.buttonFill(control)
        border.width: Look.breeze && !control.flat ? 1 : 0
        border.color: Look.frameColour(control)
    }
}
