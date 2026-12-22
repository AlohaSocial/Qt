// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// G31 — the question before something that cannot be taken back: what will
// happen, Cancel, and a button named after the action.
//
//     confirm.ask(qsTr("Delete this draft?"), qsTr("…"), qsTr("Delete"), () => …)
Dialog {
    id: root
    property string message: ""
    property var action: null

    function ask(title, message, button, action) {
        root.title = Theme.plain(title)
        root.message = message
        root.action = action
        root.standardButton(Dialog.Ok).text = button
        root.open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: parent ? Math.min(400, parent.width - Theme.s6) : 400
    modal: true
    standardButtons: Dialog.Cancel | Dialog.Ok
    onAccepted: if (root.action) root.action()
    Text {
        width: root.availableWidth
        textFormat: Text.PlainText
        text: root.message
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
}
