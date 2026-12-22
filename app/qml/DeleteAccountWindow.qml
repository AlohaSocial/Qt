// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Deleting the Social account. Typing the handle is what the server asks for
// and deliberately no password: an account that signs in through its
// organisation has none to give.
ServerPageWindow {
    id: root
    title: qsTr("Delete account")
    width: 520
    height: 560
    nextcloudOnly: true
    nextcloudReason: qsTr("Deleting is a Nextcloud action rather than a fediverse one, so it needs your Nextcloud connection. Connect it in Settings and come back.")
    readonly property var moving: session.pages.moving
    /// This account's whole handle, as its server writes it.
    property string own: ""
    property bool deleting: false

    onLoadRequested: {
        root.own = ""
        root.ask(root.moving.ownHandle(), (handle) => root.own = handle)
    }
    onVisibleChanged: if (!root.visible) { typed.clear(); root.deleting = false }

    function remove() {
        root.deleting = true
        // Once it is gone the app signs out of it, which closes this window.
        root.ask(root.moving.deleteAccount(typed.text), null, (error, call) => {
            root.deleting = false
            root.error = root.moving.reason(call.code, error)
        })
    }

    component Said: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        color: Theme.label
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }

    PageHeading { text: qsTr("What happens") }
    Said { text: qsTr("Everything you posted here is deleted, everyone you follow is unfollowed, and every server that knew this account is told to forget it.") }
    Said { text: qsTr("Your Nextcloud account is not touched: your files, calendar and chat stay as they are. Only an account made here just for Social goes along with it.") }
    Said { text: qsTr("It cannot be undone."); color: Theme.destructive; font.bold: true }
    SettingsHint { text: qsTr("The handle is held for a while so nobody else can take it the moment you let it go. A new account under a different handle can be made straight away.") }
    Button {
        text: qsTr("Take a copy first…")
        flat: true
        onClicked: session.pages.open("moving")
    }

    PageHeading { visible: root.own.length > 0; text: qsTr("Type your handle to confirm") }
    TextField {
        id: typed
        Layout.fillWidth: true
        visible: root.own.length > 0
        enabled: !root.deleting
        placeholderText: root.own
        Accessible.name: qsTr("Your handle, %1").arg(root.own)
    }
    Button {
        visible: root.own.length > 0
        text: root.deleting ? qsTr("Deleting…") : qsTr("Delete this Social account…")
        enabled: !root.deleting && root.moving.isHandle(typed.text, root.own)
        onClicked: question.open()
    }

    Dialog {
        id: question
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(420, parent ? parent.width - Theme.s5 : 420)
        modal: true
        title: Theme.plain(qsTr("Delete %1?").arg("@" + root.own))
        contentItem: ColumnLayout {
            Said { text: qsTr("Your posts and follows go, and every server that knew you is told. This cannot be undone.") }
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Delete for good"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.remove()
    }
}
