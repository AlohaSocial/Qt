// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// G42 — a small burst of dots from an action the reader just turned on
// (a like, a boost). Nothing under Reduce motion.
Item {
    id: root
    property color color: Theme.accent
    /// 0 → 1 over one burst; every dot follows it.
    property real progress: 0
    width: 0; height: 0

    function play() {
        if (Theme.reduceMotion) return
        animation.restart()
    }

    Repeater {
        model: 7
        delegate: Rectangle {
            required property int index
            readonly property real angle: index * 2 * Math.PI / 7 - Math.PI / 2
            readonly property real travel: 6 + 12 * (1 - Math.pow(1 - root.progress, 3))
            width: 4; height: 4; radius: 2
            color: root.color
            visible: animation.running
            opacity: root.progress < 0.15 ? root.progress / 0.15 : 1 - (root.progress - 0.15) / 0.85
            x: Math.cos(angle) * travel - width / 2
            y: Math.sin(angle) * travel - height / 2
        }
    }

    NumberAnimation {
        id: animation
        target: root
        property: "progress"
        from: 0; to: 1
        duration: 420
    }
}
