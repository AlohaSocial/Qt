// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

// A push button. `highlighted` is the window's primary action
// (libadwaita's suggested-action, an accent-filled Breeze button). A
// destructive button is a highlighted one whose palette.accent is the
// destructive colour — the same convention reads correctly under Fluent.
T.Button {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Look.padding
    horizontalPadding: control.flat && control.text === "" ? Look.padding : Look.horizontalPadding
    spacing: 6
    icon.width: 16
    icon.height: 16
    icon.color: textColour
    font.weight: control.highlighted || Look.adwaita ? Font.DemiBold : Font.Normal

    readonly property color textColour: control.highlighted ? control.palette.highlightedText
                                                            : control.palette.buttonText

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.textColour
    }

    background: Rectangle {
        implicitWidth: Look.controlHeight
        implicitHeight: Look.controlHeight
        radius: Look.radius
        opacity: control.enabled ? 1 : 0.5
        color: control.highlighted
               ? (control.down ? Qt.darker(control.palette.accent, 1.15)
                  : control.hovered ? Qt.lighter(control.palette.accent, 1.08)
                  : control.palette.accent)
               : control.flat && !control.hovered && !control.down && !control.checked
                 ? "transparent"
               : control.checked && Look.adwaita ? Look.alpha(control.palette.buttonText, 0.25)
               : Look.buttonFill(control)
        border.width: Look.breeze && !control.flat && !control.highlighted ? 1 : 0
        border.color: Look.frameColour(control)
        FocusRing { control: control }
    }
}
