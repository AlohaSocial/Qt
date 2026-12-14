// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

T.ItemDelegate {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    padding: 8
    horizontalPadding: 12
    spacing: 8
    icon.width: 16
    icon.height: 16
    icon.color: control.palette.text
    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        alignment: control.display === IconLabel.IconOnly || control.display === IconLabel.TextUnderIcon
                   ? Qt.AlignCenter : Qt.AlignLeft
        icon: control.icon
        text: control.text
        font: control.font
        color: control.palette.text
    }
    background: Rectangle {
        implicitHeight: Look.breeze ? 32 : 36
        radius: Look.itemRadius
        color: control.down || control.highlighted ? Look.alpha(control.palette.highlight, Look.breeze ? 0.25 : 0.12)
             : control.hovered ? Look.alpha(control.palette.text, 0.06) : "transparent"
        border.width: Look.breeze && (control.highlighted || control.hovered) ? 1 : 0
        border.color: Look.alpha(control.palette.highlight, 0.6)
    }
}
