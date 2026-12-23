// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Initials on a stable per-account hue are drawn first, so the same person is
// the same colour every time and a row never waits on the network to lay out.
// The real avatar fades in over them.
Rectangle {
    id: root
    property string initials: "?"
    property int hue: 0
    property int size: 44
    property url source

    implicitWidth: size
    implicitHeight: size
    radius: size / 2
    color: Qt.hsla(hue / 360, Theme.dark ? 0.35 : 0.45,
                   Theme.dark ? 0.32 : 0.72, 1.0)

    Text {
        anchors.centerIn: parent
        textFormat: Text.PlainText
        text: root.initials
        color: Theme.dark ? "#f6efea" : "#3a2b22"
        font.pointSize: Theme.footnote
        font.bold: true
        visible: avatar.status !== Image.Ready
    }

    // Cut round by the image provider: a radius does not clip children, and
    // an effect shader draws nothing under the software renderer.
    Image {
        id: avatar
        anchors.fill: parent
        source: root.source.toString().length > 0
                ? "image://round/" + encodeURIComponent(root.source.toString()) : ""
        asynchronous: true
        cache: true
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: Math.round(root.size * Screen.devicePixelRatio)
        sourceSize.height: Math.round(root.size * Screen.devicePixelRatio)
        opacity: status === Image.Ready ? 1 : 0
        visible: opacity > 0
        Behavior on opacity {
            enabled: !Theme.reduceMotion
            NumberAnimation { duration: Theme.fast }
        }
    }

}
