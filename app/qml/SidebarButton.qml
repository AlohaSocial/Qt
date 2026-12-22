// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// 05 §1 — opens the sidebar over a window too narrow for its column: a
// frame with its first column marked, as GNOME, Windows and macOS draw it.
ToolButton {
    id: root
    focusPolicy: Qt.TabFocus
    Accessible.name: qsTr("Show sidebar")
    ToolTip.visible: root.hovered
    ToolTip.delay: 800
    ToolTip.text: qsTr("Show sidebar")
    contentItem: Item {
        implicitWidth: 16
        implicitHeight: 16
        Shape {
            anchors.centerIn: parent
            width: 14
            height: 12
            preferredRendererType: Shape.CurveRenderer
            transform: Scale { origin.x: 7; xScale: root.mirrored ? -1 : 1 }
            ShapePath {
                strokeColor: Theme.secondaryLabel
                strokeWidth: 1.4
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: "M 2 0 L 12 0 Q 14 0 14 2 L 14 10 Q 14 12 12 12 L 2 12 Q 0 12 0 10 L 0 2 Q 0 0 2 0 Z M 5 0 L 5 12" }
            }
        }
    }
}
