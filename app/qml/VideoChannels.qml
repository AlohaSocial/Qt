// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings → Nextcloud: the channels the person's videos are posted into
// (G88). A channel is an address of its own, so it needs a handle, and the
// handle stays.
ServerSection {
    id: root
    property var list: []

    onLoadRequested: root.ask(session.pages.channels(), (data) => root.list = data)
    onCleared: root.list = []

    Repeater {
        model: root.list
        delegate: RowLayout {
            id: channel
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.s2
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: channel.modelData.name || channel.modelData.handle
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: "@" + channel.modelData.handle
                          + (channel.modelData.description ? " · " + channel.modelData.description : "")
                    textFormat: Text.PlainText
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
            Text {
                visible: !!channel.modelData.default
                text: qsTr("Default")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
            Button {
                text: qsTr("Edit")
                Accessible.name: qsTr("Edit %1").arg(channel.modelData.name || channel.modelData.handle)
                flat: true
                onClicked: editor.edit(channel.modelData)
            }
        }
    }
    SettingsHint {
        visible: root.list.length === 0 && root.pending === 0 && root.error.length === 0
        text: qsTr("No channels yet") + ". " + qsTr("Your first video makes one. Or make one now and post into it.")
    }
    Button {
        text: qsTr("New channel…")
        flat: true
        onClicked: editor.edit(null)
    }

    Dialog {
        id: editor
        property var channel: null
        property string error: ""
        property bool busy: false
        function edit(channel) {
            editor.channel = channel
            editor.error = ""
            editor.busy = false
            handle.text = channel ? channel.handle : ""
            nameField.text = channel ? channel.name : ""
            about.text = channel ? channel.description : ""
            editor.open()
        }
        function save() {
            if (!ok.enabled) return
            editor.busy = true
            const call = editor.channel
                ? session.pages.updateChannel(String(editor.channel.id), nameField.text, about.text)
                : session.pages.createChannel(handle.text, nameField.text, about.text)
            root.ask(call, () => { editor.close(); root.reload() },
                     (error) => { editor.busy = false; editor.error = error })
        }
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 400
        modal: true
        title: editor.channel ? qsTr("Edit channel") : qsTr("New channel")
        onOpened: (editor.channel ? nameField : handle).forceActiveFocus()

        contentItem: ColumnLayout {
            spacing: Theme.s2
            TextField {
                id: handle
                Layout.fillWidth: true
                enabled: !editor.channel
                placeholderText: qsTr("Handle")
                Accessible.name: qsTr("Handle")
                maximumLength: 64
                validator: RegularExpressionValidator { regularExpression: /^[A-Za-z0-9_]*$/ }
                onAccepted: nameField.forceActiveFocus()
            }
            SettingsHint {
                text: qsTr("The handle is the channel's address and cannot change later. Letters, numbers and underscores.")
            }
            TextField {
                id: nameField
                Layout.fillWidth: true
                placeholderText: qsTr("Name")
                Accessible.name: qsTr("Name")
                onAccepted: editor.save()
            }
            TextField {
                id: about
                Layout.fillWidth: true
                placeholderText: qsTr("Description")
                Accessible.name: qsTr("Description")
                onAccepted: editor.save()
            }
            SettingsHint {
                visible: editor.error.length > 0
                text: editor.error
                textFormat: Text.PlainText
                color: Theme.destructive
            }
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button {
                id: ok
                text: editor.channel ? qsTr("Save") : qsTr("Create")
                highlighted: true
                enabled: !editor.busy && nameField.text.trim().length > 0 && handle.text.length > 0
                DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
                onClicked: editor.save()
            }
        }
    }
}
