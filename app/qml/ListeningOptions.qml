// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// The mini-player's speed and sleep timer behind one small button: "⋯"
// normally, the speed when it is not 1×, a moon while the timer runs.
ToolButton {
    id: root
    required property var media
    readonly property var timer: root.media.sleepTimer
    readonly property bool fast: root.media.speed !== 1

    /// What the running timer will do, or nothing.
    readonly property string timerText:
        root.timer.choice < 0 ? qsTr("Stops at the end of this track")
        : root.timer.minutesLeft > 0 ? qsTr("Stops in %1 min").arg(root.timer.minutesLeft)
        : ""
    function speedText(speed: real): string {
        return Number(speed).toLocaleString(Qt.locale(), "f", speed % 0.5 === 0 ? (speed % 1 === 0 ? 0 : 1) : 2) + "×"
    }

    text: qsTr("Playback options")
    Accessible.name: root.text
    Accessible.description: root.timerText.length > 0
                            ? qsTr("Speed %1").arg(root.speedText(root.media.speed)) + ", " + root.timerText
                            : qsTr("Speed %1").arg(root.speedText(root.media.speed))
    ToolTip.text: root.timerText.length > 0 ? root.timerText : root.text
    ToolTip.visible: hovered
    ToolTip.delay: 600
    onClicked: options.popup(root, 0, -options.height)

    contentItem: Row {
        spacing: 2
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.timer.choice !== 0 || !root.fast
            name: root.timer.choice !== 0 ? "sleep" : "more"
            fallback: root.timer.choice !== 0 ? "☾" : "⋯"
            size: 16
            color: Theme.secondaryLabel
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.fast
            textFormat: Text.PlainText
            text: root.speedText(root.media.speed)
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
        }
    }

    Menu {
        id: options
        Menu {
            title: qsTr("Speed")
            Repeater {
                model: root.media.speeds
                delegate: MenuItem {
                    required property real modelData
                    text: root.speedText(modelData)
                    checkable: true
                    checked: root.media.speed === modelData
                    onTriggered: root.media.speed = modelData
                }
            }
        }
        Menu {
            title: qsTr("Sleep timer")
            Repeater {
                model: [0, 15, 30, 45, 60, -1]
                delegate: MenuItem {
                    required property int modelData
                    text: modelData === 0 ? qsTr("Off")
                        : modelData < 0 ? qsTr("End of track") : qsTr("%1 min").arg(modelData)
                    checkable: true
                    checked: root.timer.choice === modelData
                    onTriggered: root.timer.choose(modelData)
                }
            }
        }
    }
}
