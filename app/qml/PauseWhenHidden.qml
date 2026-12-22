// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window

// A video does not play on in a window nobody sees: closed to the tray, or on
// macOS closed while the app runs on. Sound that is meant to go on without a
// window is the mini-player's.
Item {
    id: root
    signal hidden()

    Connections {
        target: root.Window.window
        function onVisibleChanged() {
            if (!root.Window.window.visible) root.hidden()
        }
    }
}
