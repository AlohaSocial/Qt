// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where to get an account, for somebody who has none anywhere yet. The
// project's own way first, the Aloha Directory, and the wider fediverse
// second. The words are the Apple app's.
Dialog {
    id: root

    /// The list of the Aloha Directory can be shown in the app.
    property bool listed: false
    signal listRequested()
    signal linkRequested(string address)

    modal: true
    title: qsTr("Get an account")
    width: Math.min(440, parent ? parent.width - Theme.s6 : 440)
    closePolicy: Popup.CloseOnEscape
    standardButtons: Dialog.Close

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.s3
        Text {
            Layout.fillWidth: true
            text: qsTr("Many Aloha Social servers welcome new people and offer free accounts. Find a friendly one "
                       + "in the Aloha Directory, create your account there, then come back and sign in.")
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("Find a server in the Aloha Directory")
            onClicked: {
                if (!root.listed) { root.linkRequested("https://directory.aloha.social/"); return }
                root.close()
                root.listRequested()
            }
        }
        Button {
            Layout.fillWidth: true
            flat: true
            text: qsTr("Find a Mastodon server")
            onClicked: root.linkRequested("https://joinmastodon.org/servers")
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Either works with this app. Your account lives on the server you pick, and you can move it later.")
            textFormat: Text.PlainText
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
    }
}
