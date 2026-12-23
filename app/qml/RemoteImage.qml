// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// 05 §4 — the blurhash placeholder is painted immediately, the real image
// cross-fades in on top of it, and there is no layout shift when it arrives
// because the aspect ratio was known before the request was made.
Item {
    id: root
    property url source
    property string blurHash: ""
    property real aspect: 4 / 3
    property int radius: Theme.radius
    property bool rounded: false
    /// The server's smaller copy of the same picture and its size in pixels,
    /// drawn where it is large enough. The full picture is the viewer's.
    property url preview
    property size previewSize: Qt.size(0, 0)

    readonly property real pixelsWide: root.width * Screen.devicePixelRatio
    readonly property real pixelsHigh: root.height * Screen.devicePixelRatio
    // Cropped to cover; a quarter larger than it is shows nowhere.
    readonly property bool previewSuffices: root.preview.toString().length > 0
        && root.previewSize.width * 1.25 >= root.pixelsWide
        && root.previewSize.height * 1.25 >= root.pixelsHigh
    /// Nothing is asked for before there is a size to ask for it at.
    readonly property url chosen: root.width <= 0 || root.height <= 0 ? ""
                                : root.previewSuffices ? root.preview : root.source

    /// Decoding again with every pixel a window is dragged wider would be a
    /// decode per frame: the size goes up in steps.
    function step(pixels) {
        const steps = [64, 128, 256, 384, 512, 768, 1024, 1536, 2048, 3072, 4096]
        for (const s of steps) {
            if (pixels <= s) return s
        }
        return Math.ceil(pixels / 1024) * 1024
    }

    Rectangle {
        anchors.fill: parent
        radius: root.rounded ? width / 2 : root.radius
        color: Theme.surfaceRaised
        clip: true

        Image {
            id: placeholder
            anchors.fill: parent
            visible: root.blurHash.length > 0 && real.status !== Image.Ready
            source: root.blurHash.length > 0
                    ? "image://aloha-blurhash/" + encodeURIComponent(root.blurHash)
                      + "?w=" + Math.round(root.aspect * 100) + "&h=100"
                    : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }

        Image {
            id: real
            anchors.fill: parent
            // Only from the web: what a server names may be a file: address,
            // which would make Windows sign in to the host in it.
            source: /^https?:\/\//i.test(root.chosen.toString()) ? root.chosen : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            // Decoded at about the size it is drawn rather than full size: a
            // timeline of 4000-pixel photographs is otherwise a timeline of
            // dropped frames.
            sourceSize.width: root.step(root.pixelsWide)
            sourceSize.height: root.step(root.pixelsHigh)
            // The next step of the same picture replaces it without a blink.
            // Qt 6.8 and later; before that it blinks once per step.
            property url drawn
            onStatusChanged: if (status === Image.Ready) drawn = source
            Component.onCompleted: if ("retainWhileLoading" in real) real["retainWhileLoading"] = true
            opacity: status === Image.Ready
                     || (status === Image.Loading && real.drawn.toString().length > 0
                         && real.drawn === real.source) ? 1 : 0
            Behavior on opacity {
                enabled: !Theme.reduceMotion
                NumberAnimation { duration: Theme.fast }
            }
        }
    }
}
