// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

T.ProgressBar {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    contentItem: Item {
        implicitWidth: 200
        implicitHeight: Look.breeze ? 6 : 8
        id: track
        Rectangle {
            id: bar
            width: control.indeterminate ? track.width * 0.3 : control.visualPosition * track.width
            height: track.height
            radius: height / 2
            color: control.palette.accent
            SequentialAnimation on x {
                running: control.indeterminate && control.visible
                loops: Animation.Infinite
                NumberAnimation { from: 0; to: track.width - bar.width; duration: 900; easing.type: Easing.InOutQuad }
                NumberAnimation { from: track.width - bar.width; to: 0; duration: 900; easing.type: Easing.InOutQuad }
            }
        }
    }
    background: Rectangle {
        implicitWidth: 200
        implicitHeight: Look.breeze ? 6 : 8
        radius: height / 2
        color: Look.alpha(control.palette.windowText, 0.15)
    }
}
