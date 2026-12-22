// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Moving this account's followers to another one. It cannot be taken back
// for them, so four things stand before it: the new account names this one,
// this account's own handle is typed, a question, and the password the
// server asks for.
ServerSection {
    id: root
    readonly property var moving: session.pages.moving
    /// {movedTo, movedAt, mayMove, mayMoveAt}
    property var status: null
    /// This account's whole handle, as its server writes it.
    property string own: ""
    property bool onBluesky: false
    property bool undoing: false
    nextcloudOnly: true
    nextcloudReason: qsTr("Moving away needs your Nextcloud account connected in Settings, because your server asks for it before anything this final.")

    onLoadRequested: {
        root.ask(root.moving.moveStatus(), (data) => root.status = data)
        root.ask(root.moving.ownHandle(), (handle) => root.own = handle)
        // Most accounts have none there; then there is nothing to choose.
        root.ask(session.pages.blueskyIdentity(), (data) => root.onBluesky = !!data.active, () => root.onBluesky = false)
    }
    onCleared: { root.status = null; root.own = ""; root.onBluesky = false; question.close(); password.close() }

    function answered(data) {
        password.close()
        root.status = data
        target.clear()
        confirm.clear()
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.status && root.status.movedTo.length > 0
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            text: root.status ? qsTr("This account has moved to %1.").arg(root.status.movedTo) : ""
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Button {
            text: qsTr("Undo the move…")
            flat: true
            onClicked: { root.undoing = true; password.ask(qsTr("Undo the move")) }
        }
        SettingsHint { text: qsTr("You can post and follow from here again afterwards. The followers who left don't come back by themselves.") }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.status && root.status.movedTo.length === 0 && root.own.length > 0
        spacing: Theme.s2
        SettingsHint {
            visible: !!root.status && !root.status.mayMove
            text: root.status && !root.status.mayMove
                  ? qsTr("This account moved recently. It can move again on %1.")
                        .arg(root.status.mayMoveAt.toLocaleDateString(Qt.locale(), Locale.LongFormat)) : ""
        }
        TextField {
            id: target
            Layout.fillWidth: true
            enabled: !!root.status && root.status.mayMove
            placeholderText: "new@server.example"
            Accessible.name: qsTr("Address of the new account")
        }
        SettingsHint {
            text: qsTr("The new account has to name this one as an alias first. Your followers are moved; your posts stay here, and so does your copy.")
        }
        TextField {
            id: confirm
            Layout.fillWidth: true
            enabled: target.enabled
            placeholderText: qsTr("Type %1 to confirm").arg(root.own)
            Accessible.name: placeholderText
        }
        RowLayout {
            visible: root.onBluesky
            spacing: Theme.s2
            Text { text: qsTr("Your Bluesky account"); color: Theme.label; font.pointSize: Theme.footnote }
            ComboBox {
                id: bluesky
                readonly property var values: ["deactivate", "keep"]
                model: [qsTr("Switch it off"), qsTr("Leave it as it is")]
                Accessible.name: qsTr("Your Bluesky account")
            }
        }
        Button {
            text: qsTr("Move away…")
            enabled: target.enabled && target.text.trim().length > 2 && root.pending === 0
                     && root.moving.isHandle(confirm.text, root.own)
            onClicked: question.open()
        }
    }

    Dialog {
        id: question
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(440, parent ? parent.width - Theme.s5 : 440)
        modal: true
        title: Theme.plain(qsTr("Move this account to %1?").arg(target.text.trim()))
        contentItem: ColumnLayout {
            Text {
                Layout.fillWidth: true
                text: qsTr("Your followers are told to follow the new account instead, and this one stops posting. Their servers do the rest; it cannot be pushed back by undoing it.")
                color: Theme.label
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Move my followers"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: { root.undoing = false; password.ask(qsTr("Move this account")) }
    }
    PasswordDialog {
        id: password
        onConfirmed: (typed) => root.ask(root.undoing ? root.moving.undoMove(typed)
                                                      : root.moving.moveAway(target.text, confirm.text, bluesky.values[bluesky.currentIndex], typed),
                                         (data) => root.answered(data),
                                         (error, call) => password.refuse(root.moving.reason(call.code, error)))
    }
}
