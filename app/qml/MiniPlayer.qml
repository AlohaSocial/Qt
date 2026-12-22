// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G22 — what is playing, docked under the content: the track, play/pause,
// previous/next, a seek bar, the volume, and a way to stop. It stays while
// the reader moves between modes, because the player belongs to the window.
Rectangle {
    id: root
    required property var player
    required property var track
    /// session.media: the speed and the sleep timer.
    required property var media
    property int volume: 100
    signal volumeRequested(int value)
    signal seeked()
    signal previousRequested()
    signal nextRequested()
    signal stopRequested()
    signal openRequested()

    implicitHeight: 56
    color: Theme.surfaceRaised
    visible: root.track !== null

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.separator
    }
    RowLayout {
        anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3 }
        spacing: Theme.s2
        ToolButton {
            text: qsTr("Previous")
            contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
            onClicked: root.previousRequested()
            Accessible.name: qsTr("Previous")
        }
        ToolButton {
            text: root.player.playing ? qsTr("Pause") : qsTr("Play")
            contentItem: Icon { name: root.player.playing ? "pause" : "play"
                                fallback: root.player.playing ? "⏸" : "▶"; size: 18; color: Theme.label }
            onClicked: root.player.togglePlay()
            Accessible.name: text
        }
        ToolButton {
            text: qsTr("Next")
            contentItem: Icon { name: "forward"; fallback: "›"; size: 16; color: Theme.label }
            onClicked: root.nextRequested()
            Accessible.name: qsTr("Next")
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.track ? root.track.title : ""
                color: Theme.label
                font.pointSize: Theme.footnote
                font.bold: true
                elide: Text.ElideRight
                Accessible.role: Accessible.Link
                Accessible.name: text
                TapHandler { onTapped: root.openRequested() }
                KeyboardPress { onPressed: root.openRequested() }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    textFormat: Text.PlainText
                    text: root.track ? root.track.artist : ""
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                    Layout.maximumWidth: 160
                }
                Slider {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 72
                    from: 0
                    to: Math.max(1, root.player.duration)
                    value: root.player.position
                    onMoved: { root.player.seek(value); root.seeked() }
                    Accessible.name: qsTr("Position")
                }
                Text {
                    textFormat: Text.PlainText
                    text: root.clock(root.player.position) + " / " + root.clock(root.player.duration)
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
            }
        }
        ToolButton {
            text: root.player.muted ? qsTr("Unmute") : qsTr("Mute")
            contentItem: Icon { name: root.player.muted ? "volume-off" : "volume"; fallback: "♪"
                                size: 16; color: Theme.label }
            onClicked: root.player.muted = !root.player.muted
            Accessible.name: text
        }
        Slider {
            Layout.preferredWidth: 80
            from: 0
            to: 100
            value: root.volume
            onMoved: root.volumeRequested(value)
            Accessible.name: qsTr("Volume")
        }
        ListeningOptions { media: root.media }
        ToolButton {
            text: qsTr("Stop")
            contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.label }
            onClicked: root.stopRequested()
            Accessible.name: qsTr("Stop")
        }
    }
}
