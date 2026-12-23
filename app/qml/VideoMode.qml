// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 06 §3 — an adaptive grid of 16:9 cards, minimum 320 px: thumbnail with a
// duration badge, title from the first line of the body, channel row.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    /// G20 — the watch page: {statusId, url, title, author, accountId, preview, description}
    signal openVideo(var video)
    spacing: 0

    ModeToolbar { Layout.fillWidth: true; feed: root.feed }

    // G20 — what was started and not finished.
    ColumnLayout {
        Layout.fillWidth: true
        visible: session.continueWatching.length > 0
        spacing: Theme.s1
        Text {
            Layout.leftMargin: Theme.s3
            Layout.topMargin: Theme.s2
            text: qsTr("Continue watching")
            color: Theme.label
            font.pointSize: Theme.footnote
            font.bold: true
        }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 118
            Layout.leftMargin: Theme.s3
            orientation: ListView.Horizontal
            spacing: Theme.s2
            clip: true
            model: session.continueWatching
            delegate: Item {
                id: resume
                required property var modelData
                width: 176
                height: 118
                RemoteImage {
                    width: parent.width
                    height: 99
                    source: resume.modelData.preview
                    radius: Theme.radius
                    rounded: true
                }
                // How far along, as a bar along the foot of the still.
                Rectangle {
                    y: 96; width: parent.width; height: 3; color: Qt.rgba(0, 0, 0, 0.3)
                    Rectangle { height: parent.height; color: Theme.accent
                                width: parent.width * resume.modelData.position / Math.max(1, resume.modelData.duration) }
                }
                Text {
                    y: 101
                    width: parent.width
                    textFormat: Text.PlainText
                    text: resume.modelData.title
                    color: Theme.label
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
                TapHandler { onTapped: root.openVideo(resume.modelData) }
                KeyboardPress { onPressed: root.openVideo(resume.modelData) }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Continue %1").arg(resume.modelData.title)
            }
        }
    }

    GridView {
        id: grid
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.feed.model
        reuseItems: true
        cellWidth: Math.max(320, width / Math.max(1, Math.floor(width / 380)))
        cellHeight: cellWidth * 9 / 16 + 74
        FeedPaging { view: grid; feed: root.feed }
        footer: FeedFooter { view: grid; feed: root.feed }
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: card
            required property string statusId
            required property string videoUrl
            required property string accountId
            required property string contentStyled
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
                        Icon {
                            anchors.centerIn: parent
                            name: "play"; fallback: "▶"; color: "white"
                            size: 20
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
                            textFormat: Text.PlainText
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
                            textFormat: Text.PlainText
                            text: card.authorName + " · " + card.timeAgo
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            Accessible.role: Accessible.Button
            Accessible.name: (card.contentPlain.split("\n")[0] || qsTr("Video")) + ", " + card.authorName
            KeyboardPress {
                id: press
                onPressed: root.openVideo({ statusId: card.statusId, url: card.videoUrl,
                                           title: card.contentPlain.split("\n")[0] || qsTr("Video"),
                                           author: card.authorName, accountId: card.accountId,
                                           preview: card.attachmentUrl, description: card.contentStyled })
            }
            TapHandler {
                onTapped: press.pressed()
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: grid.count === 0 }
    }
}
