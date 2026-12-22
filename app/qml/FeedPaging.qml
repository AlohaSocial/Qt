// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Reads on in a mode's list before its end comes into view. A list shorter
// than its view is filled up, but not for ever: a mode that picks its posts
// out itself may go through thousands to find a screenful, and from then on
// the reader says when (FeedFooter).
Item {
    id: root
    required property var view
    required property var feed
    /// How many screens before the end.
    property real ahead: 1.5
    property int filled: 0
    visible: false

    function look(scrolled) {
        const v = root.view
        if (!v || !v.visible || v.height <= 0 || v.count === 0
            || root.feed.loading || root.feed.exhausted || root.feed.canLookFurther) {
            return
        }
        if (v.contentY + v.height * (1 + root.ahead) < v.originY + v.contentHeight) {
            return
        }
        if (scrolled) {
            root.filled = 0
        } else if (++root.filled > 3) {
            return
        }
        root.feed.loadOlder()
    }

    Connections {
        target: root.view
        // By wheel, finger, scroll bar or key: somebody is reading.
        function onContentYChanged() { root.look(true) }
        function onHeightChanged() { root.look(false) }
        function onVisibleChanged() { root.look(false) }
    }
    Connections {
        target: root.feed
        function onStateChanged() { if (!root.feed.loading) Qt.callLater(root.look, false) }
        function onSourceChanged() { root.filled = 0 }
    }
}
