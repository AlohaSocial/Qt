// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

T.MenuBar {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    padding: 2
    leftPadding: 4
    delegate: MenuBarItem {}
    contentItem: Row {
        spacing: control.spacing
        Repeater { model: control.contentModel }
    }
    background: Rectangle {
        implicitHeight: 30
        color: control.palette.window
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Look.alpha(control.palette.windowText, 0.12)
        }
    }
}
