// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shared chrome for the media modes: the mode's own refresh and status line,
// plus whatever controls the mode adds.
Rectangle {
    id: root
    required property var feed
    property alias extra: slot.children

    implicitHeight: row.implicitHeight + Theme.s2 * 2
    color: Theme.background

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    RowLayout {
        id: row
        anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3
                  topMargin: Theme.s2; bottomMargin: Theme.s2 }
        spacing: Theme.s2

        // G12 — whose posts the mode is drawn from.
        SourceSwitcher {
            choices: root.feed.sourceChoices
            current: root.feed.source
            onChosen: (key) => root.feed.setSource(key)
        }
        Item { implicitWidth: Theme.s2; visible: slot.children.length > 0 }

        Row { id: slot; spacing: Theme.s1 }

        Item { Layout.fillWidth: true }

        Text {
            textFormat: Text.PlainText
            text: root.feed.statusText
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            elide: Text.ElideRight
            Layout.maximumWidth: 320
        }

        Button {
            text: qsTr("Refresh")
            enabled: !root.feed.loading
            onClicked: root.feed.refresh()
        }
    }
}
