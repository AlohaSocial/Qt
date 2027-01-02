// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick

// 05 §2 — the edges of a window that draws its own frame (GNOME): resizing
// from every edge and corner, and the faint outline libadwaita gives a
// window. Laid over the whole window; only its edges take the mouse. A
// maximised or full-screen window has neither.
Item {
    id: root
    anchors.fill: parent
    z: 10000
    visible: Theme.headerBar

    required property var hostWindow
    /// libadwaita's window corner radius.
    readonly property int radius: 12
    readonly property bool windowed: root.hostWindow !== null
                                     && root.hostWindow.visibility === Window.Windowed
    readonly property int grip: Theme.windowResizeGrip

    Rectangle {
        anchors.fill: parent
        visible: root.windowed
        radius: root.radius
        color: "transparent"
        border.width: 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(0, 0, 0, 0.14)
    }

    component Grip: MouseArea {
        required property int edges
        enabled: root.windowed
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        onPressed: root.hostWindow.startSystemResize(edges)
    }

    Grip { edges: Qt.LeftEdge; cursorShape: Qt.SizeHorCursor
           anchors { left: parent.left; top: parent.top; bottom: parent.bottom
                     topMargin: root.grip * 2; bottomMargin: root.grip * 2 }
           width: root.grip }
    Grip { edges: Qt.RightEdge; cursorShape: Qt.SizeHorCursor
           anchors { right: parent.right; top: parent.top; bottom: parent.bottom
                     topMargin: root.grip * 2; bottomMargin: root.grip * 2 }
           width: root.grip }
    Grip { edges: Qt.TopEdge; cursorShape: Qt.SizeVerCursor
           anchors { top: parent.top; left: parent.left; right: parent.right
                     leftMargin: root.grip * 2; rightMargin: root.grip * 2 }
           height: root.grip }
    Grip { edges: Qt.BottomEdge; cursorShape: Qt.SizeVerCursor
           anchors { bottom: parent.bottom; left: parent.left; right: parent.right
                     leftMargin: root.grip * 2; rightMargin: root.grip * 2 }
           height: root.grip }
    Grip { edges: Qt.TopEdge | Qt.LeftEdge; cursorShape: Qt.SizeFDiagCursor
           anchors { top: parent.top; left: parent.left }
           width: root.grip * 2; height: root.grip * 2 }
    Grip { edges: Qt.TopEdge | Qt.RightEdge; cursorShape: Qt.SizeBDiagCursor
           anchors { top: parent.top; right: parent.right }
           width: root.grip * 2; height: root.grip * 2 }
    Grip { edges: Qt.BottomEdge | Qt.LeftEdge; cursorShape: Qt.SizeBDiagCursor
           anchors { bottom: parent.bottom; left: parent.left }
           width: root.grip * 2; height: root.grip * 2 }
    Grip { edges: Qt.BottomEdge | Qt.RightEdge; cursorShape: Qt.SizeFDiagCursor
           anchors { bottom: parent.bottom; right: parent.right }
           width: root.grip * 2; height: root.grip * 2 }
}
