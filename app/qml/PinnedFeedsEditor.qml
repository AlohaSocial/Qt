// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G26 — feeds pinned beside My Feed: your lists, a hashtag or a group of
// them (any of, all of, none of; this server only), your bookmarks and
// favourites. Kept per account.
Popup {
    id: root
    signal changed()
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, (parent ? parent.width : 460) - Theme.s5)
    padding: Theme.s4

    property var feeds: []
    onAboutToShow: { root.feeds = settings.pinnedFeeds.slice(); session.lists.refresh() }
    function commit(next) {
        root.feeds = next
        settings.pinnedFeeds = next
        root.changed()
    }
    function pin(feed) {
        if (root.feeds.some(f => f.kind === feed.kind && f.id === feed.id && feed.kind !== "tag")) return
        commit(root.feeds.concat([feed]))
    }
    function words(text) { return text.split(/[\s,]+/).map(w => w.replace(/^#/, "")).filter(w => w.length > 0) }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s2
        Text { text: qsTr("Pinned Feeds"); color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }
        Text {
            Layout.fillWidth: true
            visible: root.feeds.length === 0
            text: qsTr("Nothing pinned yet. Pinned feeds sit beside My Feed, Local and Global.")
            color: Theme.secondaryLabel; font.pointSize: Theme.footnote; wrapMode: Text.Wrap
        }
        Repeater {
            model: root.feeds
            delegate: RowLayout {
                id: pinnedRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: pinnedRow.modelData.title; color: Theme.label
                       font.pointSize: Theme.body; elide: Text.ElideRight }
                ToolButton {
                    enabled: pinnedRow.index > 0
                    contentItem: Icon { name: "up"; fallback: "↑"; size: 14; color: Theme.secondaryLabel }
                    Accessible.name: qsTr("Move up")
                    onClicked: { const next = root.feeds.slice(); const f = next.splice(pinnedRow.index, 1)[0]
                                 next.splice(pinnedRow.index - 1, 0, f); root.commit(next) }
                }
                ToolButton {
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.secondaryLabel }
                    Accessible.name: qsTr("Unpin %1").arg(pinnedRow.modelData.title)
                    onClicked: { const next = root.feeds.slice(); next.splice(pinnedRow.index, 1); root.commit(next) }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }

        Text { text: qsTr("Add"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s2
            Button { text: qsTr("Bookmarks"); onClicked: root.pin({ kind: "bookmarks", id: "", title: qsTr("Bookmarks") }) }
            Button { text: qsTr("Favourites"); onClicked: root.pin({ kind: "favourites", id: "", title: qsTr("Favourites") }) }
            Repeater {
                model: session.lists
                delegate: Button {
                    required property string listId
                    required property string title
                    text: Theme.plain(title)
                    onClicked: root.pin({ kind: "list", id: listId, title: title })
                }
            }
        }
        // A hashtag, or a group of them.
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Theme.s2
            rowSpacing: Theme.s1
            Text { text: qsTr("Hashtag"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TextField { id: tagField; Layout.fillWidth: true; Accessible.name: qsTr("Hashtag"); placeholderText: qsTr("photography") }
            Text { text: qsTr("Or any of"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TextField { id: anyField; Layout.fillWidth: true; Accessible.name: qsTr("Or any of"); placeholderText: qsTr("film, analog") }
            Text { text: qsTr("And all of"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TextField { id: allField; Layout.fillWidth: true; Accessible.name: qsTr("And all of") }
            Text { text: qsTr("But none of"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TextField { id: noneField; Layout.fillWidth: true; Accessible.name: qsTr("But none of") }
        }
        RowLayout {
            Layout.fillWidth: true
            CheckBox { id: localOnly; text: qsTr("This server only") }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Pin Hashtag")
                enabled: root.words(tagField.text).length > 0
                onClicked: {
                    const tag = root.words(tagField.text)[0]
                    const any = root.words(anyField.text)
                    root.pin({ kind: "tag", id: tag, title: "#" + tag + (any.length > 0 ? " +" + any.length : ""),
                               any: any, all: root.words(allField.text), none: root.words(noneField.text),
                               local: localOnly.checked })
                    tagField.clear(); anyField.clear(); allField.clear(); noneField.clear()
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Done"); highlighted: true; onClicked: root.close() }
        }
    }
}
