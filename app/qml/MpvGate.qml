// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Aloha.Media

// 13 Phase 0 P0.3 — the gate. A Qt Quick scene rendering an MpvPlayer with
// QML overlaid on top of it and animating. If this does not hold at full
// rate on all three platforms, 01 §8 is rewritten before Phase 1 proceeds.
Item {
    id: root
    property string videoSource: ""

    MpvPlayer {
        id: player
        anchors.fill: parent
        localFiles: true
        source: root.videoSource
        loop: true
        muted: true
        Component.onCompleted: play()
    }

    // The Shorts action rail is the reason this has to composite rather than
    // sit beside the video — 06 §4.
    Column {
        anchors { right: parent.right; bottom: parent.bottom; margins: 24 }
        spacing: 16
        Repeater {
            model: ["★", "↻", "↩", "⚑"]
            delegate: Rectangle {
                required property string modelData
                width: 48; height: 48; radius: 24
                color: Qt.rgba(0, 0, 0, 0.45)
                border.color: Qt.rgba(1, 1, 1, 0.25)
                Text {
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: parent.modelData
                    color: "white"
                    font.pointSize: 18
                }
            }
        }
    }

    // A moving element proves the scene graph is still animating over the
    // video rather than being blocked by it.
    Rectangle {
        id: pulse
        width: 120; height: 6; radius: 3
        color: "#ff8c5a"
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        NumberAnimation on x {
            from: 24; to: root.width - 144
            duration: 1400; loops: Animation.Infinite; easing.type: Easing.InOutQuad
        }
    }

    Rectangle {
        anchors { left: parent.left; top: parent.top; margins: 20 }
        width: caption.implicitWidth + 24
        height: caption.implicitHeight + 16
        radius: 8
        color: Qt.rgba(0, 0, 0, 0.55)
        Text {
            id: caption
            anchors.centerIn: parent
            color: "white"
            font.pointSize: 13
            textFormat: Text.PlainText
            text: "QML over libmpv — " + player.videoWidth + "×"
                  + player.videoHeight
                  + (player.ready ? "  ready" : "  loading")
                  + "  t=" + player.position.toFixed(1) + "s"
        }
    }
}
