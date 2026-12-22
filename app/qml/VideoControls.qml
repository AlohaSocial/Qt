// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G111, G20, G112 — a video's transport: play and pause, the position, the
// sound, the speed, subtitles and audio tracks from the file, and the ways
// out (full screen, a window of its own). One bar for the viewer, the
// watch page and the pop-out player.
Rectangle {
    id: root
    required property var player
    property bool canPopOut: false
    property bool canFullScreen: false
    property color ink: "#ffffff"
    /// One of the controls has the keyboard: the bar must not hide.
    readonly property bool keyboardInside: {
        for (let i = root.Window.activeFocusItem; i; i = i.parent) if (i === root) return true
        return false
    }
    signal popOutRequested()
    signal fullScreenRequested()

    implicitHeight: 44
    color: Qt.rgba(0, 0, 0, 0.55)
    radius: Theme.controlRadius

    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds))
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const mm = h > 0 ? String(m).padStart(2, "0") : String(m)
        return (h > 0 ? h + ":" : "") + mm + ":" + String(s % 60).padStart(2, "0")
    }
    readonly property var subtitleTracks: root.player.tracks.filter((t) => t.type === "sub")
    readonly property var audioTracks: root.player.tracks.filter((t) => t.type === "audio")

    RowLayout {
        anchors { fill: parent; leftMargin: Theme.s2; rightMargin: Theme.s2 }
        spacing: Theme.s1
        ToolButton {
            text: root.player.playing ? qsTr("Pause") : qsTr("Play")
            contentItem: Icon { name: root.player.playing ? "pause" : "play"
                                fallback: root.player.playing ? "⏸" : "▶"; size: 18; color: root.ink }
            onClicked: root.player.togglePlay()
            Accessible.name: text
        }
        Text {
            textFormat: Text.PlainText
            text: root.clock(root.player.position)
            color: root.ink
            font.pointSize: Theme.caption
        }
        Slider {
            Layout.fillWidth: true
            from: 0
            to: Math.max(1, root.player.duration)
            value: root.player.position
            onMoved: root.player.seek(value)
            Accessible.name: qsTr("Position")
        }
        Text {
            textFormat: Text.PlainText
            text: root.clock(root.player.duration)
            color: root.ink
            font.pointSize: Theme.caption
        }
        ToolButton {
            text: root.player.muted ? qsTr("Unmute") : qsTr("Mute")
            contentItem: Icon { name: root.player.muted ? "volume-off" : "volume"; fallback: "♪"
                                size: 16; color: root.ink }
            onClicked: root.player.muted = !root.player.muted
            Accessible.name: text
        }
        ToolButton {
            text: qsTr("Settings")
            contentItem: Icon { name: "settings"; fallback: "⚙"; size: 16; color: root.ink }
            onClicked: playbackMenu.popup()
            Accessible.name: qsTr("Speed, subtitles and sound")
            Menu {
                id: playbackMenu
                Menu {
                    title: qsTr("Speed")
                    Repeater {
                        model: [0.5, 0.75, 1, 1.25, 1.5, 2]
                        delegate: MenuItem {
                            required property real modelData
                            text: modelData === 1 ? qsTr("Normal") : modelData + "×"
                            checkable: true
                            checked: Math.abs(root.player.speed - modelData) < 0.01
                            onTriggered: root.player.speed = modelData
                        }
                    }
                }
                Menu {
                    title: qsTr("Subtitles")
                    enabled: root.subtitleTracks.length > 0
                    MenuItem {
                        text: qsTr("Off")
                        checkable: true
                        checked: !root.subtitleTracks.some((t) => t.selected)
                        onTriggered: root.player.selectTrack("sub", 0)
                    }
                    Repeater {
                        model: root.subtitleTracks
                        delegate: MenuItem {
                            required property var modelData
                            text: Theme.plain(modelData.title || modelData.lang || qsTr("Track %1").arg(modelData.id))
                            checkable: true
                            checked: modelData.selected === true
                            onTriggered: root.player.selectTrack("sub", modelData.id)
                        }
                    }
                }
                Menu {
                    title: qsTr("Sound track")
                    enabled: root.audioTracks.length > 1
                    Repeater {
                        model: root.audioTracks
                        delegate: MenuItem {
                            required property var modelData
                            text: Theme.plain(modelData.title || modelData.lang || qsTr("Track %1").arg(modelData.id))
                            checkable: true
                            checked: modelData.selected === true
                            onTriggered: root.player.selectTrack("audio", modelData.id)
                        }
                    }
                }
            }
        }
        ToolButton {
            visible: root.canPopOut
            text: qsTr("Pop out")
            contentItem: Icon { name: "external"; fallback: "↗"; size: 16; color: root.ink }
            onClicked: root.popOutRequested()
            Accessible.name: qsTr("Play in a window of its own")
            ToolTip.text: Accessible.name
            ToolTip.visible: hovered
        }
        ToolButton {
            visible: root.canFullScreen
            text: qsTr("Full screen")
            contentItem: Icon { name: "fullscreen"; fallback: "⤢"; size: 16; color: root.ink }
            onClicked: root.fullScreenRequested()
            Accessible.name: text
        }
    }
}
