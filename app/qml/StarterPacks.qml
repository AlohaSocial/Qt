// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The starter packs a server offers: a name, what it is for, and how many
// people are in it; a line saying so where there are none.
ServerSection {
    id: root
    property var packs: null
    signal opened(string slug)

    visible: session.pages.available
    onLoadRequested: root.ask(session.pages.starterPacks(), (data) => root.packs = data)
    onCleared: root.packs = null

    function origin(pack) {
        return pack.source === "bluesky"
               ? (pack.curator ? qsTr("From Bluesky, by %1").arg(pack.curator) : qsTr("From Bluesky"))
               : pack.curator ? qsTr("By %1").arg(pack.curator) : ""
    }

    Repeater {
        model: root.packs || []
        delegate: ItemDelegate {
            id: pack
            required property var modelData
            Layout.fillWidth: true
            leftPadding: Theme.s4
            text: Theme.plain(pack.modelData.name)
            onClicked: root.opened(pack.modelData.id)
            contentItem: ColumnLayout {
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: pack.text
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: pack.modelData.description || ""
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: [qsTr("%n account(s)", "", pack.modelData.size),
                           pack.modelData.topic ? "#" + pack.modelData.topic : "",
                           (pack.modelData.language || "").toUpperCase(),
                           root.origin(pack.modelData)].filter((part) => part.length > 0).join(" · ")
                    textFormat: Text.PlainText
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.packs && root.packs.length === 0
        PageHeading { text: qsTr("No starter packs") }
        SettingsHint { text: qsTr("Your administrator hasn't put any together yet.") }
    }
}
