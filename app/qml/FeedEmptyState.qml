// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// 05 §11 — empty, error and offline are each designed, not a spinner. 06 §2
// adds: the mode says once that this server cannot narrow, so results may be
// sparse.
ColumnLayout {
    id: root
    required property var feed
    width: 320
    spacing: Theme.s2

    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: root.feed.loading ? qsTr("Looking…")
            : !session.connected ? qsTr("Connect to a server to see %1")
                                   .arg(root.feed.modeName)
            : qsTr("Nothing in %1 yet").arg(root.feed.modeName)
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        visible: root.feed.sparse && !root.feed.loading
        text: qsTr("This server can't filter by media, so this mode is "
                   + "assembled here and may be sparse.")
        color: Theme.tertiaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
}
