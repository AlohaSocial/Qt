// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 06 §3 — an adaptive grid of 16:9 cards, minimum 320 px: thumbnail with a
// duration badge, title from the first line of the body, channel row.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    spacing: 0

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    GridView {
        id: grid
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        cellWidth: Math.max(320, width / Math.max(1, Math.floor(width / 380)))
        cellHeight: cellWidth * 9 / 16 + 74
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: card
            required property string statusId
            required property string contentPlain
            required property string authorName
            required property string avatarInitials
            required property int    avatarHue
            required property string avatarUrl
            required property string attachmentUrl
            required property string attachmentBlurHash
            required property string timeAgo
            required property string favouritesCount
            width: grid.cellWidth
            height: grid.cellHeight

            ColumnLayout {
                anchors { fill: parent; margins: Theme.s2 }
                spacing: Theme.s2

                RemoteImage {
                    Layout.fillWidth: true
                    Layout.preferredHeight: width * 9 / 16
                    source: card.attachmentUrl
                    blurHash: card.attachmentBlurHash
                    aspect: 16 / 9

                    Rectangle {
                        anchors.centerIn: parent
                        width: 46; height: 46; radius: 23
                        color: Qt.rgba(0, 0, 0, 0.5)
                        Text {
                            anchors.centerIn: parent
                            text: "▶"; color: "white"
                            font.pointSize: Theme.title3
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Avatar {
                        initials: card.avatarInitials
                        hue: card.avatarHue
                        source: card.avatarUrl
                        size: 26
                        Layout.alignment: Qt.AlignTop
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            Layout.fillWidth: true
                            // The title is the first line of the body.
                            text: card.contentPlain.split("\n")[0]
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                        }
                        Text {
                            Layout.fillWidth: true
                            text: card.authorName + " · " + card.timeAgo
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            TapHandler { onTapped: root.openStatus(card.statusId) }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: grid.count === 0 }
    }
}
