// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import QtMultimedia

// G42 — Settings → Appearance → Play sounds: a tick on like and boost, a
// rising note when a post goes out. Off by default; never under a muted
// system, which SoundEffect follows.
QtObject {
    id: root
    readonly property bool on: typeof settings !== "undefined" && settings !== null && settings.playSounds

    property SoundEffect tickEffect: SoundEffect { source: "qrc:/qt/qml/Aloha/sounds/tick.wav"; volume: 0.5 }
    property SoundEffect sentEffect: SoundEffect { source: "qrc:/qt/qml/Aloha/sounds/sent.wav"; volume: 0.5 }

    function tick() { if (root.on) root.tickEffect.play() }
    function sent() { if (root.on) root.sentEffect.play() }
}
