// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G77 — Add to Collection: one of your posts into one of your collections,
// or out of it again.
Popup {
    id: root
    property string statusId: ""
    property var collections: []
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(380, (parent ? parent.width : 380) - Theme.s5)
    padding: Theme.s4

    function openFor(id) {
        root.statusId = id
        root.collections = []
        root.open()
        const call = session.api("GET", "api/v1/collections")
        call.finished.connect((ok, d) => {
            if (ok && d && typeof d.length === "number") root.collections = Array.from(d)
        })
    }
    function change(collection, add) {
        const call = add ? session.api("POST", "api/v1/collections/" + collection.id + "/items", { status_id: root.statusId })
                         : session.api("DELETE", "api/v1/collections/" + collection.id + "/items/" + root.statusId)
        call.finished.connect((ok, d, error) => session.toast(
            ok ? (add ? qsTr("Added to “%1”") : qsTr("Removed from “%1”")).arg(collection.title) : error))
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s2
        Text { text: qsTr("Add to Collection"); color: Theme.label; font.pointSize: Theme.headline; font.weight: Font.DemiBold }
        Text {
            Layout.fillWidth: true
            visible: root.collections.length === 0
            text: qsTr("You have no collections yet.")
            color: Theme.secondaryLabel; font.pointSize: Theme.footnote
        }
        Repeater {
            model: root.collections
            delegate: RowLayout {
                id: entry
                required property var modelData
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: entry.modelData.title; color: Theme.label
                       font.pointSize: Theme.body; elide: Text.ElideRight }
                Button { text: qsTr("Add"); onClicked: root.change(entry.modelData, true) }
                Button { text: qsTr("Remove"); flat: true; onClicked: root.change(entry.modelData, false) }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Button { text: qsTr("Collections…"); flat: true; onClicked: { root.close(); session.showCollections() } }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Done"); onClicked: root.close() }
        }
    }
}
