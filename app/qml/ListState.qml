// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §11 — what stands in place of a list without rows: that it is loading,
// that it could not be loaded and a way to try again, or that there is
// nothing. A list that failed must not look like an empty one.
ColumnLayout {
    id: root
    property bool loading: false
    property string error: ""
    /// What an empty list says, and one still loading.
    property string empty: ""
    property string busy: qsTr("Loading…")
    signal retry()

    readonly property bool failed: !root.loading && root.error.length > 0
    spacing: Theme.s1
    onFailedChanged: if (root.failed && root.visible) said.Accessible.announce(root.error, Accessible.Polite)

    Text {
        id: said
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        visible: text.length > 0
        textFormat: Text.PlainText
        text: root.loading ? root.busy : root.failed ? root.error : root.empty
        color: root.failed ? Theme.destructive : Theme.tertiaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
        Accessible.role: root.failed ? Accessible.AlertMessage : Accessible.StaticText
        Accessible.name: text
    }
    Button {
        Layout.alignment: Qt.AlignHCenter
        visible: root.failed
        flat: true
        text: qsTr("Try again")
        onClicked: root.retry()
    }
}
