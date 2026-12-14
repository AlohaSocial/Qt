// SPDX-License-Identifier: MIT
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

    property string nowPlayingTitle: ""
    property string nowPlayingArtist: ""

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: track
            required property string statusId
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
                        name: "play"
                        fallback: "▶"
                        color: Theme.accent
                        size: 14
                    }
                    TapHandler {
                        onTapped: {
                            root.nowPlayingTitle = track.contentPlain.split("\n")[0]
                            root.nowPlayingArtist = track.authorName
                        }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        text: track.contentPlain.split("\n")[0]
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: track.authorName
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Text {
                    text: track.timeAgo
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
            }
            TapHandler { onTapped: root.openStatus(track.statusId) }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: list.count === 0 }
    }

    // The docked mini-player. Background playback and the system media
    // controls are AlohaPlatform's NowPlayingService — 09 §6.
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 46
        visible: root.nowPlayingTitle.length > 0
        color: Theme.surfaceRaised
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: 1
            color: Theme.separator
        }
        RowLayout {
            anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3 }
            spacing: Theme.s3
            Icon { name: "play"; fallback: "▶"; color: Theme.accent; size: 14 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: root.nowPlayingTitle
                    color: Theme.label
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: root.nowPlayingArtist
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
            Icon {
                name: "close"
                fallback: "✕"
                color: Theme.tertiaryLabel
                size: 14
                TapHandler { onTapped: root.nowPlayingTitle = "" }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
    }
}
