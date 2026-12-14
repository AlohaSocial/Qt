// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 06 §5 — grid by default, feed as the alternative. The toggle lives in the
// mode's toolbar and is remembered.
ColumnLayout {
    id: root
    required property var feed
    signal openStatus(string id)
    signal openMedia(var attachments, int index, string author)
    spacing: 0

    property bool gridLayout: true

    ModeToolbar {
        Layout.fillWidth: true
        feed: root.feed
        extra: Row {
            spacing: Theme.s1
            Repeater {
                model: [qsTr("Grid"), qsTr("Feed")]
                delegate: Rectangle {
                    required property int index
                    required property string modelData
                    height: 22
                    width: label.implicitWidth + Theme.s3
                    radius: 11
                    color: (index === 0) === root.gridLayout
                           ? Theme.accentMuted : "transparent"
                    border.width: (index === 0) === root.gridLayout ? 0 : 1
                    border.color: Theme.separator
                    Text {
                        id: label
                        anchors.centerIn: parent
                        text: modelData
                        color: (index === 0) === root.gridLayout
                               ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                    TapHandler { onTapped: root.gridLayout = (index === 0) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }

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
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: Item {
            required property string statusId
            required property string attachmentUrl
            required property string attachmentBlurHash
            required property int    attachmentCount
            required property string attachmentAlt
            required property bool   sensitive
            required property var    attachments
            required property string authorName
            width: grid.cellWidth
            height: grid.cellHeight

            RemoteImage {
                anchors { fill: parent; margins: 1 }
                source: parent.sensitive ? "" : parent.attachmentUrl
                blurHash: parent.attachmentBlurHash
                aspect: 1
                radius: 2
            }
            // A multi-attachment post carries a stack badge.
            Rectangle {
                anchors { right: parent.right; top: parent.top; margins: Theme.s2 }
                visible: parent.attachmentCount > 1
                width: 18; height: 18; radius: 4
                color: Qt.rgba(0, 0, 0, 0.6)
                Text {
                    anchors.centerIn: parent
                    text: "⧉"
                    color: "white"
                    font.pointSize: Theme.caption
                }
            }
            TapHandler {
                onTapped: root.openMedia(parent.attachments, 0, parent.authorName)
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        FeedEmptyState { anchors.centerIn: parent; feed: root.feed
                         visible: grid.count === 0 }
    }

    // The single-column large-image feed people expect from a photo app.
    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: !root.gridLayout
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
