// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The other accounts this one says are the same person: what an old server
// looks for before it sends followers here.
ServerSection {
    id: root
    readonly property var moving: session.pages.moving
    property var aliases: []
    nextcloudOnly: true
    nextcloudReason: qsTr("Aliases are kept by your Nextcloud. Connect it to see and change them here.")
    onLoadRequested: root.ask(root.moving.aliases(), (list) => root.aliases = list)
    onCleared: root.aliases = []

    function refused(error, call) { root.error = root.moving.reason(call.code, error) }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        TextField {
            id: field
            Layout.fillWidth: true
            placeholderText: "me@other.example"
            Accessible.name: qsTr("Address of the other account")
            onAccepted: if (add.enabled) add.clicked()
        }
        Button {
            id: add
            text: qsTr("Add alias")
            enabled: field.text.trim().length > 2 && root.pending === 0
            onClicked: root.ask(root.moving.addAlias(field.text), (list) => { root.aliases = list; field.clear() }, root.refused)
        }
    }
    Repeater {
        model: root.aliases
        delegate: RowLayout {
            id: row
            required property string modelData
            Layout.fillWidth: true
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                text: row.modelData
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                elide: Text.ElideMiddle
            }
            Button {
                text: qsTr("Remove")
                Accessible.name: qsTr("Remove alias %1").arg(row.modelData)
                flat: true
                enabled: root.pending === 0
                onClicked: root.ask(root.moving.removeAlias(row.modelData), (list) => root.aliases = list, root.refused)
            }
        }
    }
    SettingsHint {
        text: qsTr("An alias says another account is also you. It is what lets followers be carried across when one account moves to the other.")
    }
}
