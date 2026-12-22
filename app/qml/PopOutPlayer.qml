// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Aloha.Media

// G112 — a video in a small window of its own that stays above the others,
// which is what a desktop has instead of picture-in-picture.
Window {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    width: 480
    height: 300
    minimumWidth: 280
    minimumHeight: 180
    title: root.videoTitle
    color: "black"
    flags: Qt.Window | Qt.WindowStaysOnTopHint
    property string videoTitle: qsTr("Video")

    /// `muted` as it was where it came from.
    function play(url, position, title, muted) {
        root.videoTitle = title
        player.source = url
        root.show()
        root.raise()
        player.muted = muted
        if (position > 0) {
            player.seek(position)
        }
        player.play()
    }
    onClosing: player.stop()

    MpvPlayer {
        id: player
        anchors.fill: parent
        loop: false
    }
    HoverHandler { id: hover }
    VideoControls {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s2 }
        player: player
        canFullScreen: true
        opacity: hover.hovered || !player.playing ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        onFullScreenRequested: root.visibility === Window.FullScreen ? root.showNormal() : root.showFullScreen()
    }
}
