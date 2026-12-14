// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

T.RadioButton {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    padding: 4
    spacing: 8

    indicator: Rectangle {
        implicitWidth: Look.indicatorSize
        implicitHeight: Look.indicatorSize
        x: control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: width / 2
        opacity: control.enabled ? 1 : 0.5
        color: Look.adwaita && control.checked ? control.palette.accent
             : Look.breeze ? control.palette.base
             : Look.alpha(control.palette.windowText, control.hovered ? 0.15 : 0.10)
        border.width: Look.breeze ? 1 : (control.checked ? 0 : 2)
        border.color: Look.breeze ? Look.frameColour(control)
                                  : Look.alpha(control.palette.windowText, 0.2)
        Rectangle {
            anchors.centerIn: parent
            width: Look.breeze ? 8 : 6
            height: width
            radius: width / 2
            visible: control.checked
            color: Look.adwaita ? control.palette.highlightedText : control.palette.highlight
        }
        FocusRing { control: control; controlRadius: parent.radius }
    }
    contentItem: CheckLabel {
        leftPadding: control.indicator && !control.mirrored ? control.indicator.width + control.spacing : 0
        rightPadding: control.indicator && control.mirrored ? control.indicator.width + control.spacing : 0
        text: control.text
        font: control.font
        color: control.palette.windowText
        opacity: control.enabled ? 1 : 0.5
    }
}
