// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import AlohaStyle

// libadwaita's focus ring (the accent at half strength, 2 px, just outside
// the control) or Breeze's highlight frame. Only for keyboard focus.
Rectangle {
    required property Item control
    property real controlRadius: Look.radius
    anchors.fill: parent
    anchors.margins: Look.breeze ? 0 : -2
    radius: controlRadius + (Look.breeze ? 0 : 2)
    color: "transparent"
    border.width: Look.breeze ? 1 : 2
    border.color: Look.breeze ? control.palette.highlight
                              : Qt.rgba(control.palette.accent.r, control.palette.accent.g,
                                        control.palette.accent.b, 0.5)
    visible: control.visualFocus
}
