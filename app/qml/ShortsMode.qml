// SPDX-License-Identifier: GPL-3.0-or-later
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
    // G82 — Settings → Posting → Start videos muted.
    property bool muted: root.prefs.startMuted

    readonly property var app: session
    readonly property var prefs: settings
    /// The page on screen, for the keys. var: its functions are its own.
    readonly property var currentPage: pager.currentItem

    // Navigation is discrete: Flickable's pixel-based wheel movement can
    // snap back to the same full-height delegate, and a short drag can
    // leave the highlight and the visible page at different positions.
    function movePage(direction) {
        if (pager.count <= 0)
            return
        const destination = Math.max(0, Math.min(pager.count - 1, pager.currentIndex + direction))
        pager.currentIndex = destination
        pager.positionViewAtIndex(destination, ListView.Beginning)
    }

    // High-resolution wheels/trackpads report partial deltas. One phased
    // gesture turns at most one page; ignore inertial momentum afterwards.
    property real wheelRemainder: 0
    property bool wheelPaged: false
    property bool wheelPixels: false
    Timer {
        id: wheelIdle
        interval: 180
        onTriggered: root.wheelRemainder = 0
    }

    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function(event) {
            event.accepted = true
            if (event.phase === Qt.ScrollBegin) {
                root.wheelRemainder = 0
                root.wheelPaged = false
            }
            if (event.phase === Qt.ScrollEnd || event.phase === Qt.ScrollMomentum) {
                root.wheelRemainder = 0
                return
            }
            const pixels = event.pixelDelta.y !== 0
            const delta = pixels ? event.pixelDelta.y : event.angleDelta.y
            if (delta === 0)
                return
            const phased = event.phase !== Qt.NoScrollPhase
            if (phased && root.wheelPaged)
                return
            if (root.wheelPixels !== pixels || root.wheelRemainder * delta < 0)
                root.wheelRemainder = 0
            root.wheelPixels = pixels
            root.wheelRemainder += delta
            if (!phased)
                wheelIdle.restart()
            const threshold = pixels ? 48 : 120
            if (Math.abs(root.wheelRemainder) >= threshold) {
                root.movePage(root.wheelRemainder < 0 ? 1 : -1)
                root.wheelRemainder = 0
                root.wheelPaged = phased
            }
        }
    }

    // Keep the visible page aligned until a deliberate vertical swipe has
    // finished. A tap remains a playback action; a small/cancelled swipe
    // never leaves two half-visible videos.
    DragHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchScreen | PointerDevice.TouchPad
        xAxis.enabled: false
        property real swipeDistance: 0
        // Qt resets activeTranslation before the exclusive ungrab signal.
        onActiveTranslationChanged: if (active) swipeDistance = activeTranslation.y
        onGrabChanged: function(transition, point) {
            if (transition === PointerDevice.GrabExclusive) {
                swipeDistance = 0
            } else if (transition === PointerDevice.UngrabExclusive) {
                const distance = swipeDistance
                swipeDistance = 0
                const threshold = Math.max(48, Math.min(96, pager.height * 0.15))
                if (Math.abs(distance) >= threshold)
                    root.movePage(distance < 0 ? 1 : -1)
            }
        }
    }

    focus: true
    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_J: case Qt.Key_Down: root.movePage(1); break
        case Qt.Key_K: case Qt.Key_Up:   root.movePage(-1); break
        case Qt.Key_M: root.muted = !root.muted; break
        case Qt.Key_Space: case Qt.Key_P:
            if (root.currentPage) root.currentPage.togglePlayback()
            break
        // The short on screen, by its own id: the keys used to act on the
        // Home timeline's row with the same index.
        case Qt.Key_L: root.app.toggleFavourite(root.feed.model.statusIdAt(pager.currentIndex)); break
        case Qt.Key_B: root.app.toggleBoost(root.feed.model.statusIdAt(pager.currentIndex)); break
        default: return
        }
        event.accepted = true
    }

    PauseWhenHidden { onHidden: if (root.currentPage) root.currentPage.wantsPlay = false }

    ListView {
        id: pager
        anchors.fill: parent
        model: root.feed.model
        orientation: ListView.Vertical
        objectName: "shortsPager"
        interactive: false
        // Explicit paging owns position and never leaves half a page.
        highlightMoveDuration: 0
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // 06 §4 — at most 3 live players; everything else is a poster.
        cacheBuffer: height * 2
        // A refresh resets the model, which leaves no current page until
        // the reader scrolls — and with none, nothing plays and the keys
        // act on nothing. The first short is the current one.
        onCountChanged: {
            if (count > 0 && currentIndex < 0)
                currentIndex = 0
            if (currentIndex >= 0)
                positionViewAtIndex(currentIndex, ListView.Beginning)
        }
        onHeightChanged: if (currentIndex >= 0)
            positionViewAtIndex(currentIndex, ListView.Beginning)
        // One short is one screen: a handful before the last, more is asked for.
        FeedPaging { view: pager; feed: root.feed; ahead: 4 }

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
            required property string videoUrl
            required property string accountId
            required property bool   bookmarked
            required property string statusUrl

            width: pager.width
            height: pager.height
            // Tab stays with the short on screen.
            enabled: page.current

            // Only the visible page and its immediate neighbours get a
            // player; the rest show the poster frame.
            readonly property bool live: Math.abs(index - pager.currentIndex) <= 1
            readonly property bool current: index === pager.currentIndex

            // The currently visible short recovers the redacted counts the
            // same way as a StatusRow, without restarting its video player.
            property bool countsReady: false
            readonly property bool wantsCounts: Theme.showCounts && page.current && page.visible
            function updateCounts() {
                if (!root.app) return
                page.countsReady = root.app.statusCountsReady(page.statusId)
                if (page.wantsCounts && !page.countsReady)
                    root.app.requestStatusCounts(page.statusId)
            }
            onStatusIdChanged: updateCounts()
            onWantsCountsChanged: updateCounts()
            Component.onCompleted: updateCounts()
            Connections {
                target: root.app
                function onStatusCountsReset() { page.updateCounts() }
                function onStatusCountsRefreshed(id) {
                    if (id === page.statusId) page.countsReady = root.app.statusCountsReady(id)
                }
            }

            // 06 §4 — a sensitive short shows the blurhash until clicked,
            // unless Settings → Reading says to show sensitive media.
            property bool revealed: false
            readonly property bool covered:
                page.sensitive && !root.prefs.alwaysShowSensitiveMedia && !page.revealed

            // Settings → Reading → Play videos automatically decides whether
            // a short starts when it comes on screen; a click, Space or P
            // starts and stops it either way.
            property bool wantsPlay: page.current && root.prefs.autoplayVideo
            onCurrentChanged: page.wantsPlay = page.current && root.prefs.autoplayVideo
            onWantsPlayChanged: page.syncPlayback()

            // var: MpvPlayer is registered at run time.
            readonly property var player: playerLoader.item

            function syncPlayback() {
                if (!page.player) {
                    return
                }
                if (page.current && page.wantsPlay) {
                    page.player.play()
                } else {
                    page.player.pause()
                }
            }
            function togglePlayback() {
                if (page.covered) {
                    // Revealing is consent to see it, and to play it.
                    page.revealed = true
                    page.wantsPlay = true
                } else {
                    page.wantsPlay = !page.wantsPlay
                }
            }

            Rectangle { anchors.fill: parent; color: "black" }

            RemoteImage {
                anchors.fill: parent
                // The poster stays until the player has a frame. (The id
                // inside the Loader's component is not visible from here.)
                visible: !page.live || !page.player || !page.player.ready
                source: page.covered ? "" : page.attachmentUrl
                blurHash: page.attachmentBlurHash
                aspect: 9 / 16
                radius: 0
            }

            Loader {
                id: playerLoader
                anchors.fill: parent
                active: page.live && !page.covered
                sourceComponent: MpvPlayer {
                    // The video itself, not its still (finding 1).
                    source: page.videoUrl.length > 0 ? page.videoUrl : page.attachmentUrl
                    // G21 — a short loops, or hands over to the next one.
                    loop: !root.prefs.autoAdvanceShorts || root.prefs.reduceMotion
                    muted: root.muted
                    onFinished: if (page.current && !loop) root.movePage(1)
                    // Only the visible page plays, and only when it should.
                    onReadyChanged: if (ready) page.syncPlayback()
                }
                onLoaded: page.syncPlayback()
            }

            // Paused: say so, and say how to start it.
            Rectangle {
                anchors.centerIn: parent
                visible: page.current && !page.covered && !page.wantsPlay
                width: 64; height: 64; radius: 32
                color: Qt.rgba(0, 0, 0, 0.5)
                Icon {
                    anchors.centerIn: parent
                    name: "play"
                    fallback: "\u25b6"
                    color: "white"
                    size: 18
                }
            }

            // 06 §4 — sensitive shorts are not autoplayed; they show the
            // blurhash and a click to play. That is a consent decision.
            Rectangle {
                anchors.centerIn: parent
                visible: page.covered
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
                    textFormat: Text.PlainText
                    text: page.handle
                    color: "white"
                    font.pointSize: Theme.footnote
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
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
                    // G21 — whose short it is.
                    TapHandler { onTapped: root.app.openProfile(page.accountId) }
                    KeyboardPress { onPressed: root.app.openProfile(page.accountId) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Open %1's profile").arg(page.authorName)
                }
                ShortsRailButton {
                    icon: "like-filled"; glyph: "★"; label: Theme.showCounts && page.countsReady ? page.favouritesCount : ""
                    active: page.favourited; activeColor: Theme.favourite
                    description: page.favourited ? qsTr("Remove from favorites") : qsTr("Favorite")
                    onTriggered: root.app.toggleFavourite(page.statusId)
                }
                ShortsRailButton {
                    icon: "boost"; glyph: "↻"; label: Theme.showCounts && page.countsReady ? page.reblogsCount : ""
                    active: page.reblogged; activeColor: Theme.boost
                    description: page.reblogged ? qsTr("Undo boost") : qsTr("Boost")
                    onTriggered: root.app.toggleBoost(page.statusId)
                }
                ShortsRailButton {
                    icon: "reply"; glyph: "↩"; label: Theme.showCounts && page.countsReady ? page.repliesCount : ""
                    description: qsTr("Comments")
                    onTriggered: root.openStatus(page.statusId)
                }
                ShortsRailButton {
                    icon: page.bookmarked ? "bookmark-filled" : "bookmark"; glyph: "⚑"
                    active: page.bookmarked; activeColor: Theme.bookmark
                    description: page.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark")
                    onTriggered: root.app.toggleBookmark(page.statusId)
                }
                ShortsRailButton {
                    icon: "more"; glyph: "⋯"
                    description: qsTr("More")
                    onTriggered: shortMenu.popup()
                    Menu {
                        id: shortMenu
                        MenuItem { text: qsTr("Open post"); onTriggered: root.openStatus(page.statusId) }
                        MenuItem { text: qsTr("Open %1's profile").arg(Theme.plain(page.authorName))
                                   onTriggered: root.app.openProfile(page.accountId) }
                        MenuItem { text: qsTr("Copy link"); enabled: page.statusUrl.length > 0
                                   onTriggered: root.app.copyLink(page.statusId) }
                        MenuItem { text: qsTr("Open in browser"); enabled: page.statusUrl.length > 0
                                   onTriggered: root.app.activateLink(page.statusUrl, "url") }
                        MenuSeparator {}
                        MenuItem { text: qsTr("Report…"); onTriggered: root.app.report(page.statusId) }
                    }
                }
                ShortsRailButton {
                    icon: root.muted ? "volume-off" : "volume"; glyph: root.muted ? "✕" : "♪"
                    description: root.muted ? qsTr("Unmute") : qsTr("Mute")
                    onTriggered: root.muted = !root.muted
                }
            }

            // A click plays or pauses (and reveals a sensitive short);
            // double-click likes, as double-tap does on the phone.
            TapHandler {
                onSingleTapped: page.togglePlayback()
                onDoubleTapped: root.app.toggleFavourite(page.statusId)
            }
        }
    }

    FeedEmptyState {
        anchors.centerIn: parent
        feed: root.feed
        visible: pager.count === 0
    }
    // The last one, and none in the stretch before it: whether to go on.
    Button {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter
                  bottomMargin: Theme.s3 }
        visible: pager.count > 0 && pager.currentIndex === pager.count - 1
                 && root.feed.canLookFurther
        text: qsTr("Look further back")
        font.pointSize: Theme.footnote
        onClicked: root.feed.loadOlder()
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
            text: qsTr("J/K move  ·  Space play  ·  L favorite  ·  B boost  ·  M mute")
            color: Qt.rgba(1, 1, 1, 0.75)
            font.pointSize: Theme.caption
        }
    }
}
