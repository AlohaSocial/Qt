// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One scrolling page of settings. Its own file so every page has the same
// margins and the same scroll behaviour without five copies of a ScrollView.
ScrollView {
    id: root
    objectName: "settingsPage"
    default property alias content: inner.data

    clip: true
    contentWidth: availableWidth
    // ScrollView measures the child's height, not its y offset. Count both
    // margins explicitly so the last setting (or hint) never gets cut off.
    contentHeight: inner.implicitHeight + Theme.s4 * 2

    // A Tab/Shift+Tab traversal can put focus below the current viewport.
    // Keep that control visible without changing the scroll of other pages.
    function revealFocus() {
        if (!root.visible || !root.contentItem)
            return
        const item = root.Window.activeFocusItem
        let inside = false
        for (let ancestor = item; ancestor; ancestor = ancestor.parent) {
            if (ancestor === inner) {
                inside = true
                break
            }
        }
        if (!inside)
            return
        const flick = root.contentItem
        const top = item.mapToItem(flick.contentItem, 0, 0).y
        const bottom = top + item.height
        const origin = flick.originY
        const end = Math.max(origin, origin + flick.contentHeight - flick.height)
        let y = flick.contentY
        if (top < y + Theme.s4 || item.height > flick.height - Theme.s4 * 2)
            y = top - Theme.s4
        else if (bottom > y + flick.height - Theme.s4)
            y = bottom - flick.height + Theme.s4
        flick.contentY = Math.max(origin, Math.min(end, y))
    }
    Connections {
        target: root.Window.window
        function onActiveFocusItemChanged() { Qt.callLater(root.revealFocus) }
    }

    ColumnLayout {
        id: inner
        objectName: "settingsPageContent"
        width: Math.max(0, root.availableWidth - Theme.s5 * 2)
        height: implicitHeight
        x: Theme.s5
        y: Theme.s4
        spacing: Theme.s3
    }
}
