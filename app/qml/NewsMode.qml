// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G23 — News: posts that share an article, which only a server that can
// pick them out offers (only_news). The same rows as My Feed, as Android
// draws them.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    signal openMedia(var attachments, int index, string author)
    spacing: 0

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        cacheBuffer: height * 2
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        onContentYChanged: {
            if (count > 0 && indexAt(contentX, contentY + height) >= count - 10) {
                root.feed.loadOlder()
            }
        }

        delegate: StatusRow {
            onOpenRequested: (id) => root.openStatus(id)
            onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
        }

        FeedEmptyState {
            anchors.centerIn: parent
            feed: root.feed
            visible: list.count === 0
        }
    }
}
