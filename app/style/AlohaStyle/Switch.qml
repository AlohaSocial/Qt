// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

// libadwaita's switch: a 46 × 26 pill, the accent when on, a 20 px knob.
T.Switch {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    padding: 4
    spacing: 8

    indicator: Rectangle {
        implicitWidth: Look.breeze ? 36 : 46
        implicitHeight: Look.breeze ? 18 : 26
        x: control.text ? (control.mirrored ? control.width - width - control.rightPadding
                                            : control.leftPadding)
                        : control.leftPadding + (control.availableWidth - width) / 2
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: height / 2
        opacity: control.enabled ? 1 : 0.5
        color: control.checked ? control.palette.accent
                               : Look.alpha(control.palette.windowText, control.hovered ? 0.2 : 0.15)
        Behavior on color { ColorAnimation { duration: 100 } }
        Rectangle {
            readonly property int inset: Look.breeze ? 2 : 3
            x: control.checked ? parent.width - width - inset : inset
            anchors.verticalCenter: parent.verticalCenter
            width: parent.height - inset * 2
            height: width
            radius: width / 2
            color: Look.dark && !control.checked ? "#dededf" : "#ffffff"
            border.width: Look.breeze ? 1 : 0
            border.color: Look.alpha(control.palette.windowText, 0.2)
            Behavior on x { NumberAnimation { duration: 100 } }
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
