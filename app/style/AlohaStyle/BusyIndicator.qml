// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Shapes
import AlohaStyle

// libadwaita's spinner: a three-quarter arc turning.
T.BusyIndicator {
    id: control
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: 4
    contentItem: Item {
        implicitWidth: 24
        implicitHeight: 24
        opacity: control.running ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Shape {
            id: arc
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Look.alpha(control.palette.windowText, 0.75)
                strokeWidth: 2.5
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: arc.width / 2
                    centerY: arc.height / 2
                    radiusX: arc.width / 2 - 2
                    radiusY: arc.height / 2 - 2
                    startAngle: 0
                    sweepAngle: 270
                }
            }
            RotationAnimator on rotation {
                running: control.running && control.visible
                from: 0
                to: 360
                duration: 1000
                loops: Animation.Infinite
            }
        }
    }
}
