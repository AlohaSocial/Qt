// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// 06 §5 — grid by default, feed as the alternative. The toggle lives in the
// mode's toolbar and is remembered.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    signal openMedia(var attachments, int index, string author)
    function focusContent() { (root.gridLayout ? grid : feedList).forceActiveFocus() }
    spacing: 0

    property bool gridLayout: true
    // Settings → Reading → Always show sensitive media.
    readonly property bool showSensitive: settings.alwaysShowSensitiveMedia

    ModeToolbar {
        Layout.fillWidth: true
        feed: root.feed
        extra: Row {
            spacing: Theme.s1
            Repeater {
                model: [qsTr("Grid"), qsTr("Feed")]
                delegate: Rectangle {
                    id: chip
                    required property int index
                    required property string modelData
                    height: 22
                    width: label.implicitWidth + Theme.s3
                    radius: 11
                    color: (chip.index === 0) === root.gridLayout
                           ? Theme.accentMuted : "transparent"
                    border.width: (chip.index === 0) === root.gridLayout ? 0 : 1
                    border.color: Theme.separator
                    Text {
                        id: label
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: chip.modelData
                        color: (chip.index === 0) === root.gridLayout
                               ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: chip.modelData
                    TapHandler { onTapped: root.gridLayout = (chip.index === 0) }
                    KeyboardPress { onPressed: root.gridLayout = (chip.index === 0) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }

    // G19 — who has a story right now.
    StoriesRail {
        Layout.fillWidth: true
        onPlayRequested: (index) => storyPlayer.play(session.stories.rail, index)
    }
    StoryPlayer { id: storyPlayer }

    GridView {
        id: grid
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: root.gridLayout
        clip: true
        model: root.feed.model
        reuseItems: true
        // Adaptive, minimum 180 px cell — 06 §5.
        cellWidth: Math.max(180, width / Math.max(1, Math.floor(width / 220)))
        cellHeight: cellWidth
        FeedPaging { view: grid; feed: root.feed }
        footer: FeedFooter { view: grid; feed: root.feed }
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            id: cell
            required property string statusId
            required property string attachmentUrl
            required property string attachmentBlurHash
            required property int    attachmentCount
            required property string attachmentAlt
            required property bool   sensitive
            required property var    attachments
            required property string authorName
            required property bool   favourited
            readonly property var first: cell.attachments ? cell.attachments[0] : null
            /// G24 — a sensitive photo stays covered until asked for.
            property bool revealed: false
            readonly property bool covered: cell.sensitive && !root.showSensitive && !cell.revealed
            GridView.onReused: cell.revealed = false
            width: grid.cellWidth
            height: grid.cellHeight

            RemoteImage {
                anchors { fill: parent; margins: 1 }
                source: cell.covered ? "" : cell.attachmentUrl
                preview: cell.covered || !cell.first ? "" : cell.first.preview
                previewSize: cell.first ? cell.first.previewSize : Qt.size(0, 0)
                blurHash: cell.attachmentBlurHash
                aspect: 1
                radius: 2
            }
            // A multi-attachment post carries a stack badge.
            Rectangle {
                anchors { right: parent.right; top: parent.top; margins: Theme.s2 }
                visible: cell.attachmentCount > 1
                width: 18; height: 18; radius: 4
                color: Qt.rgba(0, 0, 0, 0.6)
                Icon {
                    anchors.centerIn: parent
                    name: "copy"
                    fallback: "⧉"
                    color: "white"
                    size: 14
                }
            }
            // G24 — the sensitive cover says so and takes the first click.
            Rectangle {
                anchors.fill: parent
                visible: cell.covered
                color: Qt.rgba(0, 0, 0, 0.35)
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.s1
                    Icon { anchors.horizontalCenter: parent.horizontalCenter
                           name: "eye-off"; fallback: "○"; size: 20; color: "white" }
                    Text { text: qsTr("Sensitive"); color: "white"; font.pointSize: Theme.caption
                           anchors.horizontalCenter: parent.horizontalCenter }
                }
            }
            // G24 — a double click likes, as a double tap does on the phone;
            // the heart says so for a moment.
            Icon {
                id: likeBurst
                anchors.centerIn: parent
                name: "like-filled"
                fallback: "★"
                size: 48
                color: Theme.favourite
                opacity: 0
                NumberAnimation on opacity { id: burst; from: 1; to: 0; duration: 700; running: false }
            }
            KeyboardPress {
                id: press
                onPressed: cell.covered ? cell.revealed = true
                                             : root.openMedia(cell.attachments, 0, cell.authorName)
            }
            TapHandler {
                onSingleTapped: press.pressed()
                onDoubleTapped: {
                    if (!cell.favourited) {
                        session.toggleFavourite(cell.statusId)
                    }
                    if (!Theme.reduceMotion) {
                        burst.restart()
                    }
                }
            }
            Accessible.role: Accessible.Button
            Accessible.name: cell.covered ? qsTr("Sensitive photo by %1. Show").arg(cell.authorName)
                                          : (cell.attachmentAlt || qsTr("Photo by %1").arg(cell.authorName))
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: grid.count === 0 }
    }

    // The single-column large-image feed people expect from a photo app.
    ListView {
        id: feedList
        // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.
        activeFocusOnTab: true
        currentIndex: -1
        Keys.onPressed: (event) => { if (ListKeys.handle(feedList, event, session)) event.accepted = true }
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: !root.gridLayout
        FeedPaging { view: feedList; feed: root.feed }
        footer: FeedFooter { view: feedList; feed: root.feed }
        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: feedList.count === 0 }
        clip: true
        model: root.feed.model
        reuseItems: true
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        delegate: StatusRow {
            onOpenRequested: (id) => root.openStatus(id)
            onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
        }
    }
}
