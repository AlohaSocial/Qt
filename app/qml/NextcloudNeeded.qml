// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shown where a page needs the Nextcloud login and there is none: a few of
// the server's routes refuse the sign-in Aloha Social itself holds
// (docs/03 §4). One quiet line and the way to it.
RowLayout {
    id: root
    /// What it is needed for, as a sentence.
    property string reason: qsTr("This needs a connection to the Nextcloud your account lives on.")
    Layout.fillWidth: true
    visible: !session.nextcloudLoginAvailable
    spacing: Theme.s2

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        text: root.reason
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    Button {
        text: qsTr("Connect your Nextcloud…")
        flat: true
        onClicked: session.pages.open("settings", { page: "nextcloud" })
    }
}
