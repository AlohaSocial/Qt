// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 03 §10 — the servers with free accounts, from the Aloha Directory, and one
// of them in full: where it is, who runs it, how to reach them and its rules.
// All of these words are other people's, so none of them is markup.
ColumnLayout {
    id: root

    /// session.serverFinder.
    property var finder: null
    readonly property var server: root.finder ? root.finder.current : ({})
    readonly property bool showsOne: root.server.domain !== undefined

    /// Create an account on `domain`.
    signal createRequested(string domain)
    signal linkRequested(string address)
    /// Another page came up: whatever scrolls this goes back to its top.
    signal pageTurned()

    spacing: Theme.s3
    onShowsOneChanged: root.pageTurned()

    component QuietButton: Button {
        flat: true
        font.pointSize: Theme.caption
        palette.buttonText: Theme.secondaryLabel
    }

    // -- The list -----------------------------------------------------------
    Text {
        Layout.fillWidth: true
        visible: !root.showsOne
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Pick a server and create your account there. You can follow people on other connected "
                   + "servers. Moving to a new server depends on the features your servers support.")
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    ListState {
        id: state
        Layout.fillWidth: true
        Layout.topMargin: Theme.s3
        Layout.bottomMargin: Theme.s3
        visible: !root.showsOne && root.finder !== null && root.finder.servers.length === 0
        loading: root.finder !== null && root.finder.loading
        busy: qsTr("Asking the Aloha Directory…")
        error: root.finder !== null && root.finder.failed
               ? qsTr("The Aloha Directory could not be reached.") : ""
        empty: qsTr("The Aloha Directory lists no server with free accounts right now. Please look again later.")
        onRetry: root.finder.load()
    }
    Repeater {
        model: root.showsOne || !root.finder ? [] : root.finder.servers
        ChoiceButton {
            id: entry
            required property var modelData
            Layout.fillWidth: true
            label: entry.modelData.name
            detail: entry.modelData.description
            facts: entry.modelData.facts
            onClicked: root.finder.show(entry.modelData.domain)
        }
    }
    QuietButton {
        Layout.alignment: Qt.AlignHCenter
        visible: !root.showsOne
        text: qsTr("Open the Aloha Directory")
        onClicked: root.linkRequested(root.finder.website())
    }
    QuietButton {
        Layout.alignment: Qt.AlignHCenter
        visible: !root.showsOne
        text: qsTr("Find a Mastodon server")
        onClicked: root.linkRequested("https://joinmastodon.org/servers")
    }

    // -- One server ---------------------------------------------------------
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.showsOne
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            text: root.server.name || ""
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.title3
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Text {
            Layout.fillWidth: true
            text: root.server.domain || ""
            textFormat: Text.PlainText
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.server.about || ""
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Repeater {
            model: root.server.rows || []
            RowLayout {
                id: line
                required property var modelData
                readonly property bool linked: line.modelData.link.length > 0
                Layout.fillWidth: true
                spacing: Theme.s3
                Accessible.role: Accessible.StaticText
                Accessible.name: line.modelData.label + ": " + line.modelData.value
                Text {
                    Layout.preferredWidth: 104
                    Layout.alignment: Qt.AlignTop
                    text: line.modelData.label
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                    Accessible.ignored: true
                }
                Text {
                    Layout.fillWidth: true
                    visible: !line.linked
                    text: line.modelData.value
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                    Accessible.ignored: true
                }
                AbstractButton {
                    id: link
                    Layout.fillWidth: true
                    visible: line.linked
                    Accessible.role: Accessible.Link
                    Accessible.name: line.modelData.label
                    onClicked: root.linkRequested(line.modelData.link)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    contentItem: Text {
                        text: line.modelData.value
                        textFormat: Text.PlainText
                        color: Theme.accent
                        font.pointSize: Theme.caption
                        font.underline: link.visualFocus || link.hovered
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.topMargin: Theme.s1
            visible: rules.count > 0
            text: qsTr("Rules")
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.footnote
            font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Repeater {
            id: rules
            model: root.server.rules || []
            Text {
                required property string modelData
                required property int index
                Layout.fillWidth: true
                text: (index + 1) + ". " + modelData
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.topMargin: Theme.s2
            visible: root.server.closed === true
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("This server is not taking new people right now.")
            textFormat: Text.PlainText
            color: Theme.destructive
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Button {
            Layout.fillWidth: true
            Layout.topMargin: Theme.s2
            visible: root.server.closed !== true
            highlighted: true
            text: qsTr("Create an account here")
            onClicked: root.createRequested(root.server.domain)
        }
        CommunityRulesLine {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: root.width
            visible: root.server.closed !== true
        }
    }
}
