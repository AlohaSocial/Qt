// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

T.ToolBar {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    padding: 6
    background: Rectangle {
        implicitHeight: Look.adwaita ? 47 : 42
        color: control.palette.window
        Rectangle {
            anchors { left: parent.left; right: parent.right
                      bottom: control.position === T.ToolBar.Header ? parent.bottom : undefined
                      top: control.position === T.ToolBar.Footer ? parent.top : undefined }
            height: 1
            color: Look.alpha(control.palette.windowText, 0.12)
        }
    }
}
