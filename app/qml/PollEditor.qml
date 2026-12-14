// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 07 §3 — the poll editor. Bounds are the server's, read from /api/v2/instance
// rather than hardcoded, so a server with six options gets six.
Rectangle {
    id: root

    implicitHeight: visible ? column.implicitHeight + Theme.s3 * 2 : 0
    radius: Theme.radius
    color: Theme.surfaceRaised

    ColumnLayout {
        id: column
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s2

        Repeater {
            model: composer.pollOptions
            delegate: RowLayout {
                required property int index
                required property string modelData
                Layout.fillWidth: true
                spacing: Theme.s2

                TextField {
                    Layout.fillWidth: true
                    text: modelData
                    placeholderText: qsTr("Answer %1").arg(index + 1)
                    maximumLength: composer.maxPollOptionCharacters
                    onTextEdited: composer.setPollOption(index, text)
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    background: Rectangle { radius: 4; color: Theme.surface }
                    Accessible.name: qsTr("Poll answer %1").arg(index + 1)
                }
                ToolButton {
                    text: "✕"
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                    // Two is the floor: a poll with one answer is not a poll.
                    enabled: composer.pollOptions.length > 2
                    onClicked: composer.removePollOption(index)
                    Accessible.name: qsTr("Remove answer %1").arg(index + 1)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2

            Button {
                text: qsTr("Add answer")
                flat: true
                enabled: composer.pollOptions.length < composer.maxPollOptions
                onClicked: composer.addPollOption()
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("%1 of %2").arg(composer.pollOptions.length)
                                      .arg(composer.maxPollOptions)
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s3

            CheckBox {
                text: qsTr("Allow several answers")
                checked: composer.pollMultiple
                onToggled: composer.pollMultiple = checked
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("Closes after")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
            }
            ComboBox {
                implicitWidth: 130
                textRole: "label"
                valueRole: "seconds"
                model: [
                    { label: qsTr("1 hour"),  seconds: 3600 },
                    { label: qsTr("6 hours"), seconds: 21600 },
                    { label: qsTr("1 day"),   seconds: 86400 },
                    { label: qsTr("3 days"),  seconds: 259200 },
                    { label: qsTr("7 days"),  seconds: 604800 }
                ]
                Component.onCompleted:
                    currentIndex = Math.max(0, indexOfValue(composer.pollExpiresIn))
                onActivated: composer.pollExpiresIn = currentValue
                Accessible.name: qsTr("Poll duration")
            }
        }
    }
}
