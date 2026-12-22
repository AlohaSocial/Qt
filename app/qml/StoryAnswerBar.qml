// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The foot of a story. Under somebody else's: an emoji back, or a sentence.
// Under one's own: who watched it and what they said.
ColumnLayout {
    id: root
    required property var answers
    required property string storyId
    required property bool own
    /// How many watched; -1 where the server does not say.
    property int views: -1
    /// Somebody is writing: the story waits.
    readonly property bool busy: !root.own && (field.activeFocus || field.text.length > 0)
    signal viewersRequested()
    signal reactionsRequested()
    /// Done writing: the keys are the story's again.
    signal writingEnded()

    function clear() { field.clear() }
    function sendReply() {
        if (field.text.trim().length > 0) root.answers.reply(root.storyId, field.text)
    }

    spacing: Theme.s2

    Connections {
        target: root.answers
        function onReplied(id: string) {
            if (id !== root.storyId) return
            field.clear()
            root.writingEnded()
        }
    }

    // The story is always on black, whatever the theme: so is its ink.
    component InkButton: Button {
        id: ink
        flat: true
        contentItem: Text {
            textFormat: Text.PlainText
            text: ink.text
            color: "white"
            opacity: ink.enabled ? 1 : 0.5
            font.pointSize: ink.font.pointSize
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Theme.controlRadius
            color: Qt.rgba(1, 1, 1, ink.down ? 0.3 : ink.hovered ? 0.2 : 0.12)
            border.width: ink.visualFocus ? 2 : 0
            border.color: "white"
        }
    }

    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        visible: !root.own
        spacing: Theme.s1
        Repeater {
            model: root.answers.emoji
            delegate: InkButton {
                required property string modelData
                text: modelData
                font.pointSize: Theme.title3
                enabled: !root.answers.sending
                implicitWidth: 44
                implicitHeight: 40
                onClicked: root.answers.react(root.storyId, modelData)
                Accessible.name: qsTr("React with %1").arg(modelData)
            }
        }
    }
    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        visible: !root.own
        spacing: Theme.s2
        TextField {
            id: field
            Layout.preferredWidth: Math.min(360, root.width - 110)
            placeholderText: qsTr("Reply…")
            placeholderTextColor: Qt.rgba(1, 1, 1, 0.7)
            color: "white"
            maximumLength: root.answers.maxReply
            background: Rectangle {
                implicitHeight: 32
                radius: Theme.controlRadius
                color: Qt.rgba(1, 1, 1, 0.15)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, field.activeFocus ? 0.9 : 0.4)
            }
            onAccepted: root.sendReply()
            // First out of the field, then out of the story. And the arrows
            // move in the words, not to another story.
            Keys.onEscapePressed: (event) => { field.clear(); root.writingEnded(); event.accepted = true }
            Keys.priority: Keys.AfterItem
            Keys.onLeftPressed: (event) => event.accepted = true
            Keys.onRightPressed: (event) => event.accepted = true
            Accessible.name: qsTr("Reply to this story")
        }
        InkButton {
            text: qsTr("Send")
            enabled: !root.answers.sending && field.text.trim().length > 0
            onClicked: root.sendReply()
        }
    }
    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        visible: root.own
        spacing: Theme.s2
        InkButton {
            text: Theme.showCounts && root.views >= 0 ? qsTr("Seen by %n", "", root.views) : qsTr("Seen by")
            onClicked: root.viewersRequested()
        }
        InkButton {
            text: qsTr("Reactions")
            onClicked: root.reactionsRequested()
        }
    }
}
