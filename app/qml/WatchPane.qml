// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Aloha.Media

// G20 — a video's own page: the player with its controls, what it is
// called and who posted it, the actions, and its description. The
// comments open beside it in the thread pane, with the reply field.
// Where it was left is remembered for Continue watching.
Item {
    id: root
    /// {statusId, url, title, author, accountId, preview, description}; from
    /// Continue watching without the last.
    required property var video
    signal closeRequested()
    signal popOutRequested(string url, real position, string title, bool muted)

    /// What the server says about it: {title, description, facts, chapters, support}.
    property var details: ({})
    readonly property string title: root.details.title || root.video.title
    onVideoChanged: root.describe()
    function describe() {
        const id = root.video.statusId
        root.details = {}
        session.pages.videoDetails(id).finished.connect((ok, said) => {
            if (ok && root.video.statusId === id) root.details = said
        })
    }

    function remember() {
        if (player.duration > 0) {
            session.reportWatched({ statusId: root.video.statusId, url: root.video.url,
                                    title: root.video.title, author: root.video.author,
                                    preview: root.video.preview, position: player.position,
                                    duration: player.duration })
        }
    }
    Component.onDestruction: root.remember()
    Timer { interval: 10000; repeat: true; running: player.playing; onTriggered: root.remember() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s2
            ToolButton {
                text: qsTr("Back")
                contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                onClicked: { root.remember(); root.closeRequested() }
                Accessible.name: qsTr("Back to videos")
            }
            Text {
                Layout.fillWidth: true
                text: root.title
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.body
                font.bold: true
                elide: Text.ElideRight
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(width * 9 / 16, root.height * 0.6)
            color: "black"
            MpvPlayer {
                id: player
                anchors.fill: parent
                source: root.video.url
                loop: false
                muted: settings.startMuted
                Component.onCompleted: {
                    const resume = session.watchPosition(root.video.statusId)
                    if (resume > 5) player.seek(resume)
                    if (settings.autoplayVideo) player.play()
                }
            }
            PauseWhenHidden { onHidden: player.pause() }
            HoverHandler { id: videoHover }
            TapHandler { onTapped: player.togglePlay() }
            KeyboardPress { id: videoPress; onPressed: player.togglePlay() }
            Accessible.role: Accessible.Button
            Accessible.name: player.playing ? qsTr("Pause") : qsTr("Play")
            VideoControls {
                id: controls
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s2 }
                player: player
                canPopOut: true
                opacity: videoHover.hovered || !player.playing || videoPress.active || controls.keyboardInside ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                onPopOutRequested: { player.pause(); root.remember()
                                     root.popOutRequested(root.video.url, player.position, root.video.title,
                                                          player.muted) }
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                spacing: Theme.s2
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s3
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.video.author
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.footnote
                        Accessible.role: Accessible.Link
                        Accessible.name: qsTr("Open %1's profile").arg(root.video.author)
                        TapHandler { onTapped: session.openProfile(root.video.accountId) }
                        KeyboardPress { onPressed: session.openProfile(root.video.accountId) }
                    }
                    Button { text: qsTr("Comments"); flat: true
                             onClicked: session.openThread(root.video.statusId) }
                    Button { text: qsTr("Favorite"); flat: true
                             onClicked: session.toggleFavourite(root.video.statusId) }
                    Button { text: qsTr("Boost"); flat: true
                             onClicked: session.toggleBoost(root.video.statusId) }
                    Button { text: qsTr("Copy link"); flat: true
                             onClicked: session.copyLink(root.video.statusId) }
                }
                WatchDetails {
                    Layout.leftMargin: Theme.s3
                    Layout.rightMargin: Theme.s3
                    facts: root.details.facts || []
                    chapters: root.details.chapters || []
                    support: root.details.support || ""
                    position: player.position
                    onSeek: (seconds) => player.seek(seconds)
                }
                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s3
                    Layout.rightMargin: Theme.s3
                    text: root.details.description || root.video.description || ""
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    color: Theme.label
                    linkColor: Theme.accent
                    font.pointSize: Theme.body
                    onLinkActivated: (link) => session.activateStatusLink(root.video.statusId, link)
                }
            }
        }
    }
    Component.onCompleted: { root.describe(); session.openThread(root.video.statusId) }
}
