// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G53, G56 — the composer's Nextcloud sheets: a file from your Nextcloud
// (copied server-side, nothing travels through this computer), a GIF from
// the server's pack, a place. They open inside the composer window.
Item {
    id: root
    readonly property var nc: session.nextcloud

    function openFiles() { root.nc.list(""); files.open() }
    function openGifs() { gifs.results = []; gifs.search(""); gifs.open() }
    function openPlaces() { places.results = []; placeQuery.clear(); places.open() }

    Dialog {
        id: files
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: Math.min(parent.width - 40, 480)
        height: Math.min(parent.height - 40, 460)
        modal: true
        title: qsTr("Attach from your Nextcloud")
        standardButtons: Dialog.Cancel
        contentItem: ColumnLayout {
            spacing: Theme.s1
            RowLayout {
                ToolButton {
                    text: qsTr("Up")
                    enabled: root.nc.listingPath.length > 0
                    contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                    Accessible.name: qsTr("Up one folder")
                    onClicked: root.nc.list(root.nc.listingPath.split("/").slice(0, -1).join("/"))
                }
                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: "/" + root.nc.listingPath; color: Theme.secondaryLabel
                       font.pointSize: Theme.footnote; elide: Text.ElideMiddle }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.nc.listing
                delegate: ItemDelegate {
                    id: entry
                    required property var modelData
                    readonly property bool media: !entry.modelData.folder
                        && /^(image|video)\//.test(entry.modelData.type || "")
                    width: ListView.view.width
                    enabled: entry.modelData.folder || entry.media
                    icon.source: "image://icon/" + (entry.modelData.folder ? "lists"
                                 : (entry.modelData.type || "").startsWith("video") ? "videos" : "photos")
                                 + "/" + Theme.label.toString().substring(1)
                    icon.color: "transparent"
                    text: Theme.plain(entry.modelData.name)
                    onClicked: {
                        if (entry.modelData.folder) {
                            root.nc.list(entry.modelData.path)
                        } else {
                            composer.attachments.attachNextcloudFile("/" + entry.modelData.path)
                            files.close()
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: gifs
        property var results: []
        property string attribution: ""
        function search(q) {
            const call = session.api("GET", "api/v1/gifs?limit=40&q=" + encodeURIComponent(q))
            call.finished.connect((ok, data) => {
                if (ok) { gifs.results = data.gifs || []; gifs.attribution = data.attribution || "" }
            })
        }
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: Math.min(parent.width - 40, 520)
        height: Math.min(parent.height - 40, 480)
        modal: true
        title: qsTr("Add a GIF")
        standardButtons: Dialog.Cancel
        contentItem: ColumnLayout {
            TextField {
                Layout.fillWidth: true
                Accessible.name: placeholderText
                placeholderText: qsTr("Search GIFs")
                onTextEdited: gifTimer.restart()
                Timer { id: gifTimer; interval: 300; onTriggered: gifs.search(parent.text) }
            }
            GridView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                cellWidth: width / 4
                cellHeight: cellWidth
                model: gifs.results
                delegate: Item {
                    id: gif
                    required property var modelData
                    width: GridView.view.cellWidth
                    height: GridView.view.cellHeight
                    AnimatedImage {
                        anchors { fill: parent; margins: 2 }
                        source: gif.modelData.url
                        fillMode: Image.PreserveAspectCrop
                        playing: hover.hovered
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { composer.attachGif(gif.modelData.slug, gif.modelData.title); gifs.close() } }
                    KeyboardPress { onPressed: { composer.attachGif(gif.modelData.slug, gif.modelData.title); gifs.close() } }
                    Accessible.role: Accessible.Button
                    Accessible.name: gif.modelData.title
                }
            }
            Text {
                Layout.fillWidth: true
                visible: gifs.attribution.length > 0
                textFormat: Text.PlainText
                text: gifs.attribution
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
    }

    Dialog {
        id: places
        property var results: []
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: Math.min(parent.width - 40, 420)
        height: Math.min(parent.height - 40, 420)
        modal: true
        title: qsTr("Add a place")
        standardButtons: Dialog.Cancel
        contentItem: ColumnLayout {
            TextField {
                id: placeQuery
                Layout.fillWidth: true
                Accessible.name: placeholderText
                placeholderText: qsTr("Search for a place")
                onTextEdited: placeTimer.restart()
                Timer {
                    id: placeTimer
                    interval: 300
                    onTriggered: {
                        const call = session.api("GET", "api/v1/places/search?q=" + encodeURIComponent(placeQuery.text))
                        call.finished.connect((ok, data) => { if (ok) places.results = (data !== null && typeof data === "object" && typeof data.length === "number") ? Array.from(data) : (data.places || []) })
                    }
                }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: places.results
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: Theme.plain(modelData.name + (modelData.country ? ", " + modelData.country : ""))
                    onClicked: { composer.place = { id: modelData.id, name: modelData.name }; places.close() }
                }
            }
        }
    }
}
