// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import Aloha.Media

// A GIF playing where it stands in the list: silent, over and over, only
// while its middle is on the screen and nobody is scrolling past. Until it
// has a picture to show (and wherever it cannot be played) this is clear, and
// the still underneath is what is seen.
Item {
    id: root
    /// An address on the web; anything else is not loaded.
    property string source
    /// A film (Mastodon's gifv); otherwise a GIF file.
    property bool film: false
    property real aspect: 4 / 3
    /// Settings → Reading → Play videos automatically, and Reduce motion.
    property bool allowed: settings.autoplayVideo && !Theme.reduceMotion
    readonly property bool playing: loader.item !== null && loader.item.moving

    /// The list this stands in, if it is in one.
    readonly property var list: {
        let p = root.parent
        while (p && p.contentY === undefined) p = p.parent
        return p
    }
    readonly property bool onScreen: {
        const v = root.list
        if (!v) return true
        // Read, so that this is worked out again when the list moves or grows.
        v.contentY; v.contentHeight
        const middle = root.mapToItem(v, 0, root.height / 2).y
        return middle > 0 && middle < v.height
    }
    readonly property bool seen: root.visible && root.Window.window !== null
                                 && root.Window.window.visible
                                 && root.Window.visibility !== Window.Minimized
    readonly property bool wanted: root.allowed && root.seen && root.onScreen
                                   && /^https?:\/\//i.test(root.source)
    onWantedChanged: root.wanted ? settle.restart() : root.stop()
    Component.onCompleted: if (root.wanted) settle.restart()

    function stop() { settle.stop(); loader.active = false }

    clip: true

    // Flying past is no reason to load it.
    Timer {
        id: settle
        interval: 250
        onTriggered: {
            if (root.list && root.list.moving) settle.restart()
            else loader.active = root.wanted
        }
    }

    Loader {
        id: loader
        // As the still is drawn: the whole space filled, the rest cut off.
        anchors.centerIn: parent
        width: Math.max(root.width, root.height * root.aspect)
        height: Math.max(root.height, root.width / Math.max(0.01, root.aspect))
        active: false
        sourceComponent: root.film ? filmPlayer : gifPlayer
    }
    Component {
        id: gifPlayer
        AnimatedImage {
            readonly property bool moving: status === Image.Ready && playing
            source: root.source
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            // The frames are kept: what came over the network cannot be read
            // again, and would stop at its last one. They go with this item.
            cache: true
        }
    }
    Component {
        id: filmPlayer
        MpvPlayer {
            // Once it has moved it has a picture, also where it starts again.
            property bool moving: false
            onPositionChanged: if (videoWidth > 0 && position > 0) moving = true
            // Drawn from the start, or it would never have a first frame.
            opacity: moving ? 1 : 0.01
            source: root.source
            muted: true
            loop: true
            onReadyChanged: if (ready) play()
        }
    }
}
