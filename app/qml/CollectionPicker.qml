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
    property bool loading: false
    property string error: ""
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(380, (parent ? parent.width : 380) - Theme.s5)
    padding: Theme.s4

    function openFor(id) {
        root.statusId = id
        root.collections = []
        root.open()
        root.load()
    }
    function load() {
        root.loading = true
        const call = session.api("GET", "api/v1/collections")
        call.finished.connect((ok, d, error) => {
            root.loading = false
            root.error = ok ? "" : error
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
        ListState {
            Layout.fillWidth: true
            visible: root.collections.length === 0
            loading: root.loading
            error: root.error
            empty: qsTr("You have no collections yet.")
            onRetry: root.load()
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
