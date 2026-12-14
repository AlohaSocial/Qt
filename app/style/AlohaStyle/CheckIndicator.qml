// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes
import AlohaStyle

// The box of a check box: libadwaita's (a tinted square that fills with
// the accent and a white tick) or Breeze's (a framed square, a tick in the
// highlight colour).
Rectangle {
    id: box
    required property Item control
    // A menu item has only `checked`; a check box has a tri-state.
    readonly property bool on: control.checkState !== undefined ? control.checkState === Qt.Checked
                                                                : control.checked
    readonly property bool partial: control.checkState === Qt.PartiallyChecked
    implicitWidth: Look.indicatorSize
    implicitHeight: Look.indicatorSize
    radius: Look.breeze ? 3 : 4
    opacity: control.enabled ? 1 : 0.5
    color: Look.adwaita && (on || partial) ? control.palette.accent
         : Look.breeze ? control.palette.base
         : Look.alpha(control.palette.windowText, control.hovered ? 0.15 : 0.10)
    border.width: Look.breeze ? 1 : (on || partial ? 0 : 2)
    border.color: Look.breeze ? Look.frameColour(control)
                              : Look.alpha(control.palette.windowText, 0.2)

    Shape {
        anchors.centerIn: parent
        width: 10
        height: 8
        visible: box.on || box.partial
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Look.adwaita ? box.control.palette.highlightedText
                                      : box.control.palette.highlight
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: box.partial ? "M 1 4 L 9 4" : "M 1 4 L 4 7 L 9 1" }
        }
    }
    FocusRing { control: box.control; controlRadius: box.radius }
}
