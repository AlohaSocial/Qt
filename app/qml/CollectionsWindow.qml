// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G77 — your collections: posts you gathered under a title, public or for
// followers. Opening one shows its posts in the detail column.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Collections")
    width: 640
    height: 640
    minimumWidth: 420
    minimumHeight: 320
    color: Theme.background

    property var collections: []
    property bool loading: false
    property string error: ""
    signal openCollection(string id, string title)

    function open() { root.show(); root.raise(); root.requestActivate(); load() }
    function list(d) { return d && typeof d.length === "number" && typeof d !== "string" ? Array.from(d) : [] }
    function load() {
        loading = true
        const call = session.api("GET", "api/v1/collections")
        call.finished.connect((ok, d, error) => {
            root.loading = false
            root.error = ok ? "" : error
            if (ok) root.collections = list(d)
        })
    }
    function save(id, title, description, visibility) {
        const call = session.api(id ? "PUT" : "POST", id ? "api/v1/collections/" + id : "api/v1/collections",
                                 { title: title, description: description, visibility: visibility })
        call.finished.connect((ok, d, error) => { if (ok) load(); else session.toast(error) })
    }
    function remove(id) {
        const call = session.api("DELETE", "api/v1/collections/" + id)
        call.finished.connect((ok, d, error) => { if (ok) load(); else session.toast(error) })
    }

    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.s4
        spacing: Theme.s3
        RowLayout {
            Layout.fillWidth: true
            Text { Layout.fillWidth: true; text: qsTr("Collections"); color: Theme.label
                   font.pointSize: Theme.title3; font.weight: Font.DemiBold }
            Button { text: qsTr("New Collection…"); onClicked: editor.edit(null) }
        }
        Text {
            Layout.fillWidth: true
            visible: !root.loading && root.collections.length === 0 && root.error.length === 0
            text: qsTr("No collections yet. A collection gathers your posts under a title — "
                       + "add one from a post's menu.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        ListState {
            Layout.fillWidth: true
            visible: failed
            loading: root.loading
            error: root.error
            onRetry: root.load()
        }
        BusyIndicator { visible: root.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        GridView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: Math.floor(width / Math.max(1, Math.floor(width / 190)))
            cellHeight: 210
            model: root.collections
            delegate: Item {
                id: cell
                required property var modelData
                width: GridView.view.cellWidth
                height: GridView.view.cellHeight
                readonly property var preview: {
                    const posts = cell.modelData.posts || []
                    for (const p of posts) {
                        const media = p.media_attachments || []
                        if (media.length > 0) return media[0].preview_url || media[0].url
                    }
                    return ""
                }
                Rectangle {
                    anchors { fill: parent; margins: Theme.s1 }
                    radius: Theme.radius
                    color: cellHover.hovered ? Theme.surfaceRaised : Theme.surface
                    border.width: 1
                    border.color: Theme.separator
                    HoverHandler { id: cellHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.openCollection(cell.modelData.id, cell.modelData.title) }
                    KeyboardPress { onPressed: root.openCollection(cell.modelData.id, cell.modelData.title) }
                    Accessible.role: Accessible.Button
                    Accessible.name: cell.modelData.title
                    ColumnLayout {
                        anchors { fill: parent; margins: Theme.s2 }
                        spacing: Theme.s1
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 110
                            radius: 6
                            color: Theme.accentMuted
                            clip: true
                            RemoteImage { anchors.fill: parent; visible: cell.preview.length > 0; source: cell.preview }
                            Icon { anchors.centerIn: parent; visible: cell.preview.length === 0
                                   name: "photos"; fallback: "▦"; size: 28; color: Theme.accent }
                        }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: cell.modelData.title; color: Theme.label
                               font.pointSize: Theme.body; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Text { Layout.fillWidth: true
                               textFormat: Text.PlainText
                               text: qsTr("%n post(s)", "", cell.modelData.size || 0) + "  ·  "
                                     + (cell.modelData.visibility === "followers" ? qsTr("Followers") : qsTr("Public"))
                               color: Theme.secondaryLabel; font.pointSize: Theme.caption; elide: Text.ElideRight }
                        RowLayout {
                            spacing: Theme.s2
                            Text { text: qsTr("Edit"); color: Theme.accent; font.pointSize: Theme.caption
                                   HoverHandler { cursorShape: Qt.PointingHandCursor }
                                   Accessible.role: Accessible.Button
                                   Accessible.name: qsTr("Edit %1").arg(cell.modelData.title)
                                   KeyboardPress { clicks: true; onPressed: editor.edit(cell.modelData) } }
                            Text { text: qsTr("Delete"); color: Theme.destructive; font.pointSize: Theme.caption
                                   HoverHandler { cursorShape: Qt.PointingHandCursor }
                                   Accessible.role: Accessible.Button
                                   Accessible.name: qsTr("Delete %1").arg(cell.modelData.title)
                                   KeyboardPress { clicks: true; onPressed: { confirmDelete.target = cell.modelData; confirmDelete.open() } } }
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: editor
        property var target: null
        anchors.centerIn: parent
        width: Math.min(420, root.width - Theme.s5)
        modal: true
        title: target ? qsTr("Edit Collection") : qsTr("New Collection")
        standardButtons: Dialog.Save | Dialog.Cancel
        function edit(collection) {
            editor.target = collection
            titleField.text = collection ? collection.title : ""
            descriptionField.text = collection ? collection.description || "" : ""
            visibilityBox.currentIndex = collection && collection.visibility === "followers" ? 1 : 0
            editor.open()
            titleField.forceActiveFocus()
        }
        onAccepted: root.save(target ? target.id : "", titleField.text.trim(), descriptionField.text.trim(),
                              visibilityBox.currentIndex === 1 ? "followers" : "public")
        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.s2
            TextField { id: titleField; Layout.fillWidth: true; Accessible.name: placeholderText; placeholderText: qsTr("Title"); maximumLength: 255 }
            TextField { id: descriptionField; Layout.fillWidth: true; Accessible.name: placeholderText; placeholderText: qsTr("Description (optional)") }
            ComboBox { id: visibilityBox; Accessible.name: qsTr("Who sees it"); Layout.fillWidth: true; model: [qsTr("Public"), qsTr("Followers only")] }
        }
    }
    Dialog {
        id: confirmDelete
        property var target: null
        anchors.centerIn: parent
        width: Math.min(400, root.width - Theme.s6)
        modal: true
        title: qsTr("Delete “%1”?").arg(Theme.plain(target ? target.title : ""))
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: root.remove(target.id)
        Text { text: qsTr("The collection goes away. Its posts stay."); color: Theme.label; font.pointSize: Theme.footnote
               wrapMode: Text.Wrap; width: confirmDelete.availableWidth }
    }
}
