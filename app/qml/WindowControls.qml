// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// 05 §2 — GNOME's window buttons, for a window whose header bars are its
// title bar. Which buttons, and on which side, is the person's
// button-layout (chrome.system.windowButtonsLeft/Right); GNOME's default is
// close alone, on the right. Drawn as libadwaita draws them: a 24 px circle
// with a faint fill that deepens on hover and press.
Row {
    id: root
    /// "minimize", "maximize", "close", in order.
    property var buttons: []
    spacing: 6
    visible: Theme.headerBar && root.buttons.length > 0

    readonly property var hostWindow: root.Window.window
    readonly property bool maximized: root.hostWindow !== null
                                      && root.hostWindow.visibility === Window.Maximized

    Repeater {
        model: root.buttons
        delegate: AbstractButton {
            id: button
            required property string modelData
            width: 24
            height: 24
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            focusPolicy: Qt.NoFocus
            Accessible.role: Accessible.Button
            Accessible.name: button.modelData === "close" ? qsTr("Close")
                           : button.modelData === "minimize" ? qsTr("Minimise")
                           : root.maximized ? qsTr("Restore") : qsTr("Maximise")
            ToolTip.visible: button.hovered
            ToolTip.delay: 800
            ToolTip.text: button.Accessible.name

            onClicked: {
                const w = root.hostWindow
                if (w === null) {
                    return
                }
                if (button.modelData === "close") {
                    w.close()
                } else if (button.modelData === "minimize") {
                    w.showMinimized()
                } else if (root.maximized) {
                    w.showNormal()
                } else {
                    w.showMaximized()
                }
            }

            background: Rectangle {
                radius: width / 2
                color: Qt.rgba(Theme.label.r, Theme.label.g, Theme.label.b,
                               button.pressed ? 0.28 : button.hovered ? 0.15 : 0.10)
            }
            contentItem: Item {
                Shape {
                    anchors.centerIn: parent
                    width: 8
                    height: 8
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: Theme.label
                        strokeWidth: 1.3
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        PathSvg {
                            path: button.modelData === "close" ? "M 0 0 L 8 8 M 8 0 L 0 8"
                                : button.modelData === "minimize" ? "M 0 7 L 8 7"
                                : root.maximized ? "M 2 0 L 8 0 L 8 6 M 0 2 L 6 2 L 6 8 L 0 8 Z"
                                : "M 0 0 L 8 0 L 8 8 L 0 8 Z"
                        }
                    }
                }
            }
        }
    }
}
