// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// 05 §2 — where a window has no system title bar (GNOME), its header bars
// are the title bar: dragging one moves the window, a double click
// maximises or restores it. Put one behind a header's controls; controls on
// top keep their own clicks. Does nothing where the system draws the frame.
Item {
    id: root
    enabled: Theme.headerBar

    readonly property var hostWindow: root.Window.window

    DragHandler {
        target: null
        grabPermissions: PointerHandler.CanTakeOverFromItems
        onActiveChanged: if (active && root.hostWindow !== null) root.hostWindow.startSystemMove()
    }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onDoubleTapped: {
            const w = root.hostWindow
            if (w === null) {
                return
            }
            if (w.visibility === Window.Maximized) {
                w.showNormal()
            } else {
                w.showMaximized()
            }
        }
    }
}
