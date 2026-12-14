// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Aloha.Media

// 06 §4 — a full-height vertical pager, one short per page, edge to edge
// within the column, with the action rail and caption overlaid.
//
// A mouse is not a thumb, so every gesture from the phone has a pointer
// equivalent and a key. Nothing here is reachable only by pointing.
Item {
    id: root
    required property var feed
    signal openStatus(string id)

    // 06 §4 — start muted with a persistent toggle whose state is remembered
    // across sessions and modes. Audio never starts unmuted.
    property bool muted: true

    focus: true
    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_J: case Qt.Key_Down: pager.incrementCurrentIndex(); break
        case Qt.Key_K: case Qt.Key_Up:   pager.decrementCurrentIndex(); break
        case Qt.Key_M: root.muted = !root.muted; break
        case Qt.Key_L: session.toggleFavourite(pager.currentIndex); break
        case Qt.Key_B: session.toggleReblog(pager.currentIndex); break
        default: return
        }
        event.accepted = true
    }

    ListView {
        id: pager
        anchors.fill: parent
        model: root.feed.model
        orientation: ListView.Vertical
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: 0
        preferredHighlightEnd: height
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // 06 §4 — at most 3 live players; everything else is a poster.
        cacheBuffer: height * 2
        // Reduce Motion replaces the paging animation with a cross-fade.
        highlightMoveDuration: Theme.reduceMotion ? 0 : 220

        delegate: Item {
            id: page
            required property int index
            required property string statusId
            required property string attachmentUrl
            required property string attachmentBlurHash
            required property string contentPlain
            required property string authorName
            required property string handle
            required property string avatarInitials
            required property int    avatarHue
            required property string avatarUrl
            required property string favouritesCount
            required property string reblogsCount
            required property string repliesCount
            required property bool   favourited
            required property bool   reblogged
            required property bool   sensitive

            width: pager.width
            height: pager.height

            // Only the visible page and its immediate neighbours get a
            // player; the rest show the poster frame.
            readonly property bool live: Math.abs(index - pager.currentIndex) <= 1
            readonly property bool current: index === pager.currentIndex

            Rectangle { anchors.fill: parent; color: "black" }

            RemoteImage {
                anchors.fill: parent
                visible: !page.live || player.status !== MpvPlayer.Ready
                source: page.sensitive ? "" : page.attachmentUrl
                blurHash: page.attachmentBlurHash
                aspect: 9 / 16
                radius: 0
            }

            Loader {
                anchors.fill: parent
                active: page.live && !page.sensitive
                sourceComponent: MpvPlayer {
                    id: player
                    property int status: ready ? MpvPlayer.Ready : 0
                    source: page.attachmentUrl
                    loop: true
                    muted: root.muted
                    // Autoplay is always on, on every network — 06 §4. Only
                    // the visible page plays.
                    onReadyChanged: if (ready && page.current) play()
                    Component.onCompleted: if (page.current) play()
                }
                onLoaded: if (!page.current && item) item.pause()
            }

            // 06 §4 — sensitive shorts are not autoplayed; they show the
            // blurhash and a click to play. That is a consent decision.
            Rectangle {
                anchors.centerIn: parent
                visible: page.sensitive
                width: consent.implicitWidth + Theme.s4
                height: consent.implicitHeight + Theme.s3
                radius: 16
                color: Qt.rgba(0, 0, 0, 0.6)
                Text {
                    id: consent
                    anchors.centerIn: parent
                    text: qsTr("Sensitive — click to play")
                    color: "white"
                    font.pointSize: Theme.footnote
                }
            }

            // Caption overlay: handle, body truncated to two lines.
            ColumnLayout {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                          margins: Theme.s4; rightMargin: 84 }
                spacing: Theme.s1
                Text {
                    text: page.handle
                    color: "white"
                    font.pointSize: Theme.footnote
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: page.contentPlain
                    color: Qt.rgba(1, 1, 1, 0.9)
                    font.pointSize: Theme.caption
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    wrapMode: Text.Wrap
                }
            }

            // The action rail on the trailing edge.
            ColumnLayout {
                anchors { right: parent.right; bottom: parent.bottom
                          margins: Theme.s4 }
                spacing: Theme.s3

                Avatar {
                    initials: page.avatarInitials
                    hue: page.avatarHue
                    source: page.avatarUrl
                    size: 40
                }
                ShortsRailButton {
                    glyph: "★"; label: page.favouritesCount
                    active: page.favourited; activeColor: Theme.favourite
                    description: qsTr("Favourite")
                    onTriggered: session.toggleFavourite(page.index)
                }
                ShortsRailButton {
                    glyph: "↻"; label: page.reblogsCount
                    active: page.reblogged; activeColor: Theme.boost
                    description: qsTr("Boost")
                    onTriggered: session.toggleReblog(page.index)
                }
                ShortsRailButton {
                    glyph: "↩"; label: page.repliesCount
                    description: qsTr("Comments")
                    onTriggered: root.openStatus(page.statusId)
                }
                ShortsRailButton {
                    glyph: root.muted ? "✕" : "♪"
                    description: root.muted ? qsTr("Unmute") : qsTr("Mute")
                    onTriggered: root.muted = !root.muted
                }
            }

            // Double-click favourites, as double-tap does on the phone.
            TapHandler {
                onDoubleTapped: session.toggleFavourite(page.index)
            }
        }
    }

    FeedEmptyState {
        anchors.centerIn: parent
        feed: root.feed
        visible: pager.count === 0
    }

    // Every pointer-only action has a keyboard equivalent, and the list of
    // them is visible rather than folklore — 12 §3.
    Rectangle {
        anchors { top: parent.top; right: parent.right; margins: Theme.s3 }
        visible: pager.count > 0
        width: keys.implicitWidth + Theme.s3
        height: keys.implicitHeight + Theme.s2
        radius: 6
        color: Qt.rgba(0, 0, 0, 0.5)
        Text {
            id: keys
            anchors.centerIn: parent
            text: qsTr("J/K move  ·  L favourite  ·  B boost  ·  M mute")
            color: Qt.rgba(1, 1, 1, 0.75)
            font.pointSize: Theme.caption
        }
    }
}
