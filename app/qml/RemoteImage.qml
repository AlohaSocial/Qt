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
            source: root.source
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            // Decoded at the size it is drawnrather than full size: a
            // timeline of 4000-pixel photographs is otherwise a timeline of
            // dropped frames.
            sourceSize.width: Math.max(1, Math.round(width * Screen.devicePixelRatio))
            sourceSize.height: Math.max(1, Math.round(height * Screen.devicePixelRatio))
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity {
                enabled: !Theme.reduceMotion
                NumberAnimation { duration: Theme.fast }
            }
        }
    }
}
