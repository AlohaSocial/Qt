// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The collections on somebody's profile, as far as the reader may see them:
// a row of covers. Not there at all for a person who has none. That they
// could not be fetched is no reason to put an error on a profile.
ServerSection {
    id: root
    required property string accountId
    property var collections: []
    visible: session.pages.available && root.collections.length > 0

    function load() {
        const id = root.accountId
        root.collections = []
        if (id.length === 0 || !session.pages.available) return
        session.pages.collectionsOf(id).finished.connect((ok, data) => {
            if (ok && root.accountId === id) root.collections = data
        })
    }
    automatic: false
    onAccountIdChanged: root.load()
    onCleared: root.collections = []
    Component.onCompleted: root.load()

    function cover(collection) {
        for (const post of collection.posts || []) {
            const media = (post.sensitive ? [] : post.media_attachments || [])[0]
            if (media) return media.preview_url || media.url || ""
        }
        return ""
    }

    Text {
        text: qsTr("Collections")
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        font.bold: true
    }
    ListView {
        id: row
        Layout.fillWidth: true
        implicitHeight: 132
        orientation: ListView.Horizontal
        spacing: Theme.s2
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.collections
        ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
        delegate: ItemDelegate {
            id: cell
            required property var modelData
            required property int index
            readonly property string picture: root.cover(cell.modelData)
            width: 112
            height: 124
            padding: Theme.s1
            leftPadding: 0
            rightPadding: 0
            text: Theme.plain(cell.modelData.title)
            Accessible.name: qsTr("Collection %1, %n post(s)", "", cell.modelData.size || 0).arg(cell.modelData.title)
            onActiveFocusChanged: if (cell.activeFocus) row.positionViewAtIndex(cell.index, ListView.Contain)
            onClicked: session.pages.openCollection(cell.modelData.id, cell.modelData.title, cell.modelData.description || "")
            contentItem: ColumnLayout {
                spacing: 2
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 6
                    color: Theme.accentMuted
                    RemoteImage { anchors.fill: parent; radius: 6; visible: cell.picture.length > 0; source: cell.picture }
                    Icon {
                        anchors.centerIn: parent
                        visible: cell.picture.length === 0
                        name: "photos"; fallback: "▦"; size: 22; color: Theme.accent
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: cell.text
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: qsTr("%n post(s)", "", cell.modelData.size || 0)
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
        }
    }
}
