// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

// libadwaita's card / Breeze's frame.
T.Frame {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    padding: 12
    background: Rectangle {
        radius: Look.adwaita ? 12 : Look.radius
        color: Look.adwaita ? control.palette.base : "transparent"
        border.width: 1
        border.color: Look.alpha(control.palette.windowText, Look.adwaita ? 0.08 : 0.2)
    }
}
