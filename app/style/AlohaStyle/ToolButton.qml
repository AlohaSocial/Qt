// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

// A header-bar or toolbar button: flat until hovered, in both flavours.
T.ToolButton {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Look.padding
    horizontalPadding: control.text === "" ? Look.padding : Look.horizontalPadding - 2
    spacing: 6
    flat: true
    icon.width: 16
    icon.height: 16
    icon.color: control.palette.buttonText

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.palette.buttonText
    }

    background: Rectangle {
        implicitWidth: Look.controlHeight
        implicitHeight: Look.controlHeight
        radius: Look.radius
        opacity: control.enabled ? 1 : 0.5
        color: control.down || control.checked || control.hovered
               ? Look.buttonFill(control) : "transparent"
        border.width: Look.breeze && (control.hovered || control.down || control.visualFocus) ? 1 : 0
        border.color: Look.frameColour(control)
        FocusRing { control: control }
    }
}
