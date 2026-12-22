// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// G23 — News: posts that share an article, which only a server that can
// pick them out offers (only_news). The same rows as My Feed, as Android
// draws them.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    signal openMedia(var attachments, int index, string author)
    spacing: 0

    function focusContent() { list.forceActiveFocus() }

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    ListView {
        id: list
        // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.
        activeFocusOnTab: true
        currentIndex: -1
        Keys.onPressed: (event) => { if (ListKeys.handle(list, event, session)) event.accepted = true }
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        cacheBuffer: height * 2
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        FeedPaging { view: list; feed: root.feed }
        footer: FeedFooter { view: list; feed: root.feed }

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
