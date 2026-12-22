// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// 05 §4 — counts are hidden when zero. The whole action row is one
// accessibility group with per-action actions.
Item {
    id: root
    property string glyph: ""
    /// The platform icon, and the one for the active state (a filled star).
    property string icon: ""
    property string activeIcon: ""
    property string count: ""
    property bool   active: false
    property color  activeColor: Theme.accent
    property string description: ""
    /// G42 — burst (and tick) when the reader's own press turns this on.
    property bool celebrates: false
    signal triggered()

    property double pressedAt: 0
    onTriggered: pressedAt = Date.now()
    onActiveChanged: {
        if (root.celebrates && root.active && Date.now() - root.pressedAt < 3000) {
            burst.play()
            Sounds.tick()
        }
    }

    implicitHeight: 28
    implicitWidth: row.implicitWidth + Theme.s3

    Accessible.role: Accessible.Button
    Accessible.name: root.description
    Accessible.onPressAction: root.triggered()

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: hover.hovered ? Theme.surfaceRaised : "transparent"
        Behavior on color { enabled: !Theme.reduceMotion
                            ColorAnimation { duration: Theme.fast } }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.s1
        Icon {
            id: actionIcon
            name: root.active && root.activeIcon !== "" ? root.activeIcon : root.icon
            fallback: root.glyph
            size: 16
            color: root.active ? root.activeColor : Theme.tertiaryLabel
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            textFormat: Text.PlainText
            text: root.count
            visible: root.count.length > 0
            color: root.active ? root.activeColor : Theme.secondaryLabel
            font.pointSize: Theme.caption
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Burst {
        id: burst
        x: row.x + actionIcon.x + actionIcon.width / 2
        y: row.y + actionIcon.y + actionIcon.height / 2
        color: root.activeColor
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.triggered() }

    // G109 — every action is reachable with Tab and pressed with Space or
    // Return, with a visible ring.
    activeFocusOnTab: true
    Keys.onSpacePressed: root.triggered()
    Keys.onReturnPressed: root.triggered()
    Accessible.focusable: true
    Rectangle {
        anchors.fill: parent
        visible: root.activeFocus
        radius: 6
        color: "transparent"
        border.width: 2
        border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
    }
}
