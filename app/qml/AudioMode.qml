// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 06 §7 — a list with inline players and a persistent mini-player docked at
// the bottom. Title from the status body's first line, artist from the author.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    spacing: 0

    /// G22 — the window plays; this asks it to, with the list as the queue.
    property string playingId: ""
    signal playRequested(var queue, int index)
    // The queue: every playable row of the list, starting where asked.
    function playFrom(index) {
        const queue = []
        let start = 0
        for (let i = 0; i < list.count; ++i) {
            const row = list.itemAtIndex(i)
            if (row && row.videoUrl.length > 0) {
                if (i === index) start = queue.length
                queue.push({ statusId: row.statusId, url: row.videoUrl,
                             title: row.contentPlain.split("\n")[0] || qsTr("Audio"),
                             artist: row.authorName, artwork: row.avatarUrl })
            }
        }
        if (queue.length > 0) root.playRequested(queue, start)
    }

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        FeedPaging { view: list; feed: root.feed }
        footer: FeedFooter { view: list; feed: root.feed }
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: track
            required property string statusId
            required property int index
            required property string videoUrl
            readonly property bool isPlaying: track.statusId === root.playingId
            required property string contentPlain
            required property string authorName
            required property string avatarInitials
            required property int    avatarHue
            required property string avatarUrl
            required property string timeAgo
            width: list.width
            implicitHeight: 56

            Rectangle {
                anchors.fill: parent
                color: hover.hovered ? Theme.surface : "transparent"
            }
            HoverHandler { id: hover }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }

            RowLayout {
                anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3 }
                spacing: Theme.s3

                Rectangle {
                    width: 30; height: 30; radius: 15
                    color: Theme.accentMuted
                    Icon {
                        anchors.centerIn: parent
                        name: track.isPlaying ? "volume" : "play"
                        fallback: "▶"
                        color: Theme.accent
                        size: 14
                    }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.playFrom(track.index) }
                    KeyboardPress { onPressed: root.playFrom(track.index) }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Play")
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: track.contentPlain.split("\n")[0]
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: track.authorName
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    text: track.timeAgo
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
            }
            Accessible.role: Accessible.Button
            Accessible.name: track.contentPlain.split("\n")[0] + ", " + track.authorName
            TapHandler { onTapped: root.openStatus(track.statusId) }
            KeyboardPress { onPressed: root.openStatus(track.statusId) }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: list.count === 0 }
    }
}
