// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Aloha.Media

// 06 §8 — one component, used from every mode and from the thread view. It
// takes a list of attachments and a start index, and knows nothing about
// which mode opened it.
FocusScope {
    id: root
    anchors.fill: parent
    visible: open
    focus: open

    property bool open: false
    property var attachments: []
    property int index: 0
    property string authorName: ""
    readonly property var prefs: settings
    /// The video player while a video is showing, else null. Held as var:
    /// MpvPlayer is registered at run time, so the type is not known here.
    readonly property var video: videoLoader.item

    readonly property var current: attachments.length > 0
                                   ? attachments[Math.max(0, Math.min(index, attachments.length - 1))]
                                   : null

    function show(list, startIndex, author) {
        attachments = list || []
        index = startIndex || 0
        authorName = author || ""
        if (!open) before = root.Window.activeFocusItem
        open = attachments.length > 0
        reset()
        stage.forceActiveFocus()
    }
    /// Where the keyboard was before, and goes back to.
    property Item before: null
    function close() {
        if (!open) return
        open = false
        // The long-lived overlay must not keep an album (or its full-size
        // decoded picture) after it has been dismissed.
        attachments = []
        authorName = ""
        index = 0
        altVisible = false
        Qt.callLater(() => { if (root.before) root.before.forceActiveFocus(); root.before = null })
    }
    function next() { if (index < attachments.length - 1) { index++; reset() } }
    function previous() { if (index > 0) { index--; reset() } }
    function fit() { zoom = 1; panX = 0; panY = 0 }
    function reset() {
        fit()
        altVisible = false
        pictureMoves = prefs.autoplayVideo && !Theme.reduceMotion
    }

    property real zoom: 1
    property real panX: 0
    property real panY: 0
    property bool altVisible: false
    readonly property real maxZoom: 5
    /// A GIF starts as a video does, and a click or Space holds it.
    property bool pictureMoves: true
    function togglePlay() {
        if (root.video) root.video.togglePlay()
        else root.pictureMoves = !root.pictureMoves
    }

    // 06 §8 — arrows move, space plays, +/- zoom, 0 fits, escape dismisses.
    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_Escape: close(); break
        case Qt.Key_Left:   previous(); break
        case Qt.Key_Right:  next(); break
        case Qt.Key_Plus: case Qt.Key_Equal:
            zoom = Math.min(maxZoom, zoom * 1.25); break
        case Qt.Key_Minus:
            zoom = Math.max(1, zoom / 1.25); if (zoom === 1) fit(); break
        case Qt.Key_0: fit(); break
        case Qt.Key_Space: root.togglePlay(); break
        default: return
        }
        event.accepted = true
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.92 * backdrop)
        property real backdrop: 1
        // Drag to dismiss, with interactive scaling and backdrop fade.
        Behavior on backdrop {
            enabled: !Theme.reduceMotion
            NumberAnimation { duration: Theme.fast }
        }
        TapHandler { onTapped: root.close() }
    }

    Item {
        id: stage
        anchors.fill: parent
        anchors.margins: Theme.s5

        Loader {
            anchors.fill: parent
            objectName: "mediaViewerPictureLoader"
            active: root.open && root.current !== null && !root.current.isVideo
            visible: active
            sourceComponent: root.current && root.current.animated === true ? movingPicture : picture
        }
        Component {
            id: movingPicture
            AnimatedImage {
                source: root.open && root.current ? root.current.url : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: true   // or it plays only once, see InlineLoop
                paused: !root.pictureMoves
                scale: root.zoom
                x: root.panX
                y: root.panY
            }
        }
        Component {
            id: picture
            Image {
                source: root.current ? root.current.url : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                // The viewer deliberately decodes the original for zooming.
                // Unlike timeline thumbnails, do not keep that large pixmap
                // in the shared image cache once the viewer is closed.
                cache: false
                scale: root.zoom
                x: root.panX
                y: root.panY
                Behavior on scale {
                    enabled: !Theme.reduceMotion
                    NumberAnimation { duration: Theme.fast }
                }
            }
        }

        // Video inside the viewer uses the same player as the modes do. It
        // starts on its own only when Settings → Reading → Play videos
        // automatically is on; a click or Space plays and pauses it.
        Loader {
            id: videoLoader
            anchors.fill: parent
            // Closed, there is no player: it would go on sounding.
            active: root.open && root.current !== null && root.current.isVideo
            visible: active
            sourceComponent: MpvPlayer {
                source: root.current ? root.current.url : ""
                muted: root.prefs.startMuted
                loop: root.current !== null && root.current.kind === "gifv"
            }
            PauseWhenHidden { onHidden: if (root.video) root.video.pause() }
            onLoaded: if (root.prefs.autoplayVideo) root.video.play()
        }
        // G111 — the video's transport, over its foot.
        Loader {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                      margins: Theme.s4; bottomMargin: 72 }
            active: root.video !== null
            sourceComponent: VideoControls {
                player: root.video
                canPopOut: true
                onPopOutRequested: { const at = root.video.position; root.video.pause()
                                     popOut.play(root.current.url, at, qsTr("Video"), root.video.muted) }
            }
        }
        Rectangle {
            anchors.centerIn: parent
            visible: root.video !== null && !root.video.playing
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

        // Pinch and wheel to zoom, pan when zoomed, double-click to toggle.
        WheelHandler {
            target: null
            onWheel: (event) => {
                root.zoom = Math.max(1, Math.min(root.maxZoom,
                                                 root.zoom + event.angleDelta.y / 600))
                if (root.zoom === 1) { root.panX = 0; root.panY = 0 }
            }
        }
        DragHandler {
            enabled: root.zoom > 1
            onTranslationChanged: (delta) => {
                root.panX += delta.x
                root.panY += delta.y
            }
        }
        TapHandler {
            onSingleTapped: root.togglePlay()
            onDoubleTapped: root.zoom = root.zoom > 1 ? 1 : 2.5
        }
    }

    // Header: index, author, and the actions.
    RowLayout {
        anchors { left: parent.left; right: parent.right; top: parent.top
                  margins: Theme.s4 }
        spacing: Theme.s3

        Text {
            visible: root.attachments.length > 1
            textFormat: Text.PlainText
            text: (root.index + 1) + " / " + root.attachments.length
            color: "white"
            font.pointSize: Theme.footnote
        }
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.authorName
            color: Qt.rgba(1, 1, 1, 0.75)
            font.pointSize: Theme.footnote
            elide: Text.ElideRight
        }

        // 06 §8 — an ALT badge on any attachment carrying a description.
        // Where one is missing the badge is absent, never a fake one.
        ViewerButton {
            visible: root.current !== null && root.current.description.trim().length > 0
            label: qsTr("ALT")
            onTriggered: root.altVisible = !root.altVisible
        }
        ViewerButton {
            label: qsTr("Copy link")
            onTriggered: if (root.current) mediaActions.copyLink(root.current.url)
        }
        ViewerButton {
            label: qsTr("Save…")
            onTriggered: if (root.current) mediaActions.saveAs(root.current.url)
        }
        ViewerButton {
            label: qsTr("Open")
            onTriggered: if (root.current) session.openContentLink(root.current.url)
        }
        // G103 — into the Nextcloud underneath, in Aloha Social/Saved.
        ViewerButton {
            visible: session.nextcloud.connected
            label: qsTr("Save to Nextcloud")
            onTriggered: if (root.current) session.nextcloud.saveToFiles(root.current.url)
        }
        ViewerButton { icon: "close"; label: "✕"; Accessible.name: qsTr("Close"); onTriggered: root.close() }
    }

    // The description, shown on demand rather than over the picture.
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  margins: Theme.s4 }
        visible: root.altVisible && root.current !== null
                 && root.current.description.trim().length > 0
        height: altText.implicitHeight + Theme.s4
        radius: Theme.radius
        color: Qt.rgba(0, 0, 0, 0.8)
        Text {
            id: altText
            anchors { fill: parent; margins: Theme.s3 }
            textFormat: Text.PlainText
            text: root.current ? root.current.description : ""
            color: "white"
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // Edge affordances for moving between a status's attachments.
    ViewerButton {
        anchors { left: parent.left; verticalCenter: parent.verticalCenter
                  margins: Theme.s4 }
        Accessible.name: qsTr("Previous")
        visible: root.index > 0
        icon: "back"
        label: "‹"
        onTriggered: root.previous()
    }
    ViewerButton {
        anchors { right: parent.right; verticalCenter: parent.verticalCenter
                  margins: Theme.s4 }
        Accessible.name: qsTr("Next")
        visible: root.index < root.attachments.length - 1
        icon: "forward"
        label: "›"
        onTriggered: root.next()
    }
}
