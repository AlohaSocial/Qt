// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The starter packs a server offers: a name, what it is for, and how many
// people are in it. Nothing at all where there are none, unless the list is
// a page of its own.
ServerSection {
    id: root
    /// How many are shown before "Show all"; 0 for all of them.
    property int atMost: 0
    property bool saysWhenEmpty: false
    property var packs: null
    signal opened(string slug)

    visible: session.pages.available && (root.saysWhenEmpty || root.packs === null || root.packs.length > 0)
    onLoadRequested: root.ask(session.pages.starterPacks(), (data) => root.packs = data)
    onCleared: root.packs = null

    function origin(pack) {
        return pack.source === "bluesky"
               ? (pack.curator ? qsTr("From Bluesky, by %1").arg(pack.curator) : qsTr("From Bluesky"))
               : pack.curator ? qsTr("By %1").arg(pack.curator) : ""
    }

    Repeater {
        model: !root.packs ? [] : root.atMost > 0 ? root.packs.slice(0, root.atMost) : root.packs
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
    Button {
        visible: root.atMost > 0 && !!root.packs && root.packs.length > root.atMost
        text: qsTr("Show all")
        Accessible.name: qsTr("Show all starter packs")
        flat: true
        onClicked: session.pages.open("starter-packs")
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.saysWhenEmpty && !!root.packs && root.packs.length === 0
        PageHeading { text: qsTr("No starter packs") }
        SettingsHint { text: qsTr("Your administrator hasn't put any together yet.") }
    }
}
