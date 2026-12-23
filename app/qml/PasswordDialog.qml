// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The person's Nextcloud password, for what the server asks to be confirmed.
// It goes out with that one request and is kept nowhere; the field is emptied
// as the dialog closes.
Dialog {
    id: root
    property string doing: ""
    property string error: ""
    property bool busy: false
    signal confirmed(string password)

    function ask(what) {
        root.doing = what
        root.error = ""
        root.busy = false
        root.open()
    }
    function refuse(why) {
        root.error = why
        root.busy = false
        field.selectAll()
        field.forceActiveFocus()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(420, parent ? parent.width - Theme.s5 : 420)
    modal: true
    title: root.doing
    onOpened: field.forceActiveFocus()
    onClosed: field.clear()

    contentItem: ColumnLayout {
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            text: qsTr("Your server wants to be sure it is you. Type your Nextcloud password; it is sent once and not kept.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        TextField {
            id: field
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: qsTr("Nextcloud password")
            Accessible.name: qsTr("Nextcloud password")
            enabled: !root.busy
            onAccepted: if (go.enabled) go.clicked()
        }
        Text {
            Layout.fillWidth: true
            visible: root.error.length > 0
            text: root.error
            textFormat: Text.PlainText
            color: Theme.destructive
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
    }
    footer: DialogButtonBox {
        Button {
            text: qsTr("Cancel")
            flat: true
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        Button {
            id: go
            text: qsTr("Confirm")
            highlighted: true
            enabled: field.text.length > 0 && !root.busy
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: { root.busy = true; root.confirmed(field.text) }
        }
    }
}
