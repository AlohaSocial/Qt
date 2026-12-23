// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The hashtags at the top of your profile: up to ten, with how often each
// was used, and the ones you post with but have not featured.
ServerPageWindow {
    id: root
    title: qsTr("Featured hashtags")
    width: 440
    height: 560
    property var featured: null
    property var suggestions: []
    readonly property var unused: root.suggestions.filter(
        (s) => !(root.featured || []).some((t) => t.name === s.name.toLowerCase()))
    /// The server's own ceiling.
    readonly property int limit: 10
    readonly property bool full: !!root.featured && root.featured.length >= root.limit
    readonly property string entered: session.pages.hashtagIn(field.text)

    onLoadRequested: {
        root.ask(session.pages.featuredTags(), (data) => root.featured = data)
        root.suggest()
    }
    onVisibleChanged: if (!root.visible) field.text = ""

    function suggest() {
        // A nicety: that it failed is not worth a line.
        root.ask(session.pages.featuredTagSuggestions(), (data) => root.suggestions = data, () => {})
    }
    function add(name) {
        const typed = root.entered
        root.ask(session.pages.featureTag(name), (tag) => {
            // One already there is answered as it is, not twice.
            root.featured = (root.featured || []).filter((t) => t.name !== tag.name).concat([tag])
            if (typed === name && root.entered === typed) field.text = ""
        })
    }
    function remove(id) {
        root.ask(session.pages.unfeatureTag(id), () => {
            root.featured = (root.featured || []).filter((t) => t.id !== id)
            root.suggest()
        })
    }

    PageHeading { text: qsTr("Featured") }
    SettingsHint {
        visible: !!root.featured && root.featured.length === 0
        text: qsTr("Featured hashtags appear at the top of your profile, so people see what you post about before they scroll.")
    }
    Repeater {
        model: root.featured || []
        delegate: RowLayout {
            id: row
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.s2
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: "#" + row.modelData.name
                    textFormat: Text.PlainText
                    color: Theme.hashtag
                    font.pointSize: Theme.footnote
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    text: qsTr("%n post(s)", "", Number(row.modelData.statuses_count) || 0)
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
            }
            Button {
                text: qsTr("Remove")
                Accessible.name: qsTr("Stop featuring #%1").arg(row.modelData.name)
                flat: true
                enabled: root.pending === 0
                onClicked: root.remove(row.modelData.id)
            }
        }
    }
    SettingsHint { text: root.full ? qsTr("That is all ten there is room for.") : qsTr("Up to %1.").arg(root.limit) }

    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.featured && !root.full
        spacing: Theme.s2
        PageHeading { text: qsTr("Add one") }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            TextField {
                id: field
                Layout.fillWidth: true
                placeholderText: qsTr("hashtag")
                Accessible.name: qsTr("Hashtag to feature")
                onAccepted: if (addButton.enabled) root.add(root.entered)
            }
            Button {
                id: addButton
                text: qsTr("Feature this hashtag")
                enabled: root.entered.length > 0 && root.pending === 0
                onClicked: root.add(root.entered)
            }
        }
        Text {
            visible: field.text.trim().length > 0 && root.entered.length === 0
            text: qsTr("That isn't a hashtag.")
            color: Theme.destructive
            font.pointSize: Theme.caption
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        PageHeading { visible: root.unused.length > 0; text: qsTr("Hashtags you post with") }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s1
            Repeater {
                model: root.unused
                delegate: Button {
                    id: suggestion
                    required property var modelData
                    text: Theme.plain("#" + suggestion.modelData.name)
                    Accessible.name: qsTr("Feature #%1").arg(suggestion.modelData.name)
                    enabled: root.pending === 0
                    onClicked: root.add(suggestion.modelData.name)
                }
            }
        }
    }
}
