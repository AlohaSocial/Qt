// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §11 — empty, error and offline are each designed, not a spinner. 06 §2
// adds: the mode says once that this server cannot narrow, so results may be
// sparse.
ColumnLayout {
    id: root
    required property var feed
    readonly property bool failed: !root.feed.loading
                                   && (root.feed.offline || root.feed.errorText.length > 0)
    width: 320
    spacing: Theme.s2

    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        text: root.feed.loading ? qsTr("Looking…")
            : !session.connected ? qsTr("Connect to a server to see %1")
                                   .arg(root.feed.modeName)
            : root.feed.offline ? qsTr("You're offline")
            : root.failed ? qsTr("%1 couldn't be loaded").arg(root.feed.modeName)
            : root.feed.canLookFurther ? qsTr("Nothing in the latest posts")
            : qsTr("Nothing in %1 yet").arg(root.feed.modeName)
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        visible: text.length > 0
        textFormat: Text.PlainText
        text: root.feed.loading ? ""
            : root.feed.offline ? qsTr("Posts show up here as soon as the server answers again.")
            : root.failed ? root.feed.errorText
            : root.feed.sparse ? qsTr("This server can't filter by media, so this mode is "
                                      + "assembled here and may be sparse.") : ""
        color: Theme.tertiaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
    Button {
        Layout.alignment: Qt.AlignHCenter
        visible: session.connected && (root.failed || root.feed.canLookFurther)
        flat: true
        text: root.failed ? qsTr("Try again") : qsTr("Look further back")
        font.pointSize: Theme.footnote
        onClicked: root.failed ? root.feed.refresh() : root.feed.loadOlder()
    }
}
