// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// Discover's photos or videos: what people are looking at, as a grid. It
// asks once it is seen and goes on as it is scrolled. A sensitive picture
// stays covered; the post it opens has the way to uncover it.
GridView {
    id: root
    /// "image" or "video"
    required property string kind
    property bool loading: false
    property bool exhausted: false
    property string error: ""
    readonly property bool wanted: root.visible && session.pages.available && !desktop.focusMode
    signal openStatus(string id)

    clip: true
    cellWidth: Math.floor(width / Math.max(2, Math.round(width / 170)))
    cellHeight: cellWidth
    boundsBehavior: Flickable.StopAtBounds
    activeFocusOnTab: true
    keyNavigationEnabled: true
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
    model: ListModel { id: cells }
    Keys.onReturnPressed: if (root.currentItem) root.openStatus(root.currentItem.statusId)

    /// A first page may not fill the window, which leaves nothing to scroll.
    function fill() {
        if (root.count > 0 && root.contentY + root.height * 2 > root.contentHeight) root.load()
    }
    function load() {
        if (root.loading || root.exhausted || !root.wanted) return
        root.loading = true
        root.error = ""
        session.pages.popularMedia(root.kind, root.offset).finished.connect((ok, page, error) => {
            root.loading = false
            if (!ok) { root.error = error; return }
            root.offset += page.length
            root.exhausted = page.length === 0
            for (const post of page) {
                const media = (post.media_attachments || []).find((m) => (root.kind === "video") === (m.type !== "image"))
                              || (post.media_attachments || [])[0]
                if (!media) continue
                cells.append({ statusId: post.id, preview: media.preview_url || media.url || "",
                               blurHash: media.blurhash || "", covered: !!post.sensitive,
                               video: media.type === "video" || media.type === "gifv",
                               spoken: qsTr("Post by %1").arg(post.account.display_name || post.account.username)
                                       + (media.description ? ", " + media.description : "") })
            }
            Qt.callLater(root.fill)
        })
    }
    property int offset: 0
    function restart() {
        root.offset = 0
        root.exhausted = false
        root.loading = false
        cells.clear()
        root.load()
    }
    onWantedChanged: if (root.wanted && root.count === 0) root.load()
    Component.onCompleted: root.load()
    onContentYChanged: root.fill()
    Connections { target: session.pages; function onAccountChanged() { root.restart() } }

    delegate: Item {
        id: cell
        required property string statusId
        required property string preview
        required property string blurHash
        required property bool covered
        required property bool video
        required property string spoken
        required property int index
        width: root.cellWidth
        height: root.cellHeight
        Accessible.role: Accessible.Button
        Accessible.name: cell.spoken
        Accessible.onPressAction: root.openStatus(cell.statusId)
        RemoteImage {
            anchors { fill: parent; margins: 1 }
            radius: 2
            aspect: 1
            source: cell.covered ? "" : cell.preview
            blurHash: cell.blurHash
        }
        Icon {
            anchors { right: parent.right; top: parent.top; margins: Theme.s2 }
            visible: cell.video || cell.covered
            name: cell.covered ? "eye-off" : "play"
            fallback: cell.covered ? "◌" : "▶"
            size: 16
            color: "#ffffff"
        }
        Rectangle {
            anchors.fill: parent
            visible: root.activeFocus && root.currentIndex === cell.index
            color: "transparent"
            border { width: 2; color: Theme.accent }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: { root.currentIndex = cell.index; root.openStatus(cell.statusId) } }
    }

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.s5 * 2, 360)
        visible: root.count === 0
        spacing: Theme.s1
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.loading ? qsTr("Looking…") : root.error.length > 0 ? root.error
                : root.kind === "video" ? qsTr("No videos trending") : qsTr("No photos trending")
            textFormat: Text.PlainText
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: !root.loading && root.error.length === 0
            text: qsTr("What people here are looking at appears once there is enough of it.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
    }
}
