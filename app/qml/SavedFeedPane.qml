// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §10 — bookmarks, favourites, a hashtag and a list are one pane, because
// they are one thing: a paged list of statuses with a title. The subtitle is
// where the difference that matters is stated — a bookmark is private and a
// favourite is not.
Item {
    id: root

    readonly property var saved: session.saved

    signal openStatus(string statusId)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: header.implicitHeight + Theme.s3 * 2
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
            RowLayout {
                id: header
                anchors {
                    left: parent.left
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    leftMargin: Theme.s3
                    rightMargin: Theme.s3
                }
                spacing: Theme.s2

                ToolButton {
                    text: "‹"
                    onClicked: root.saved.close()
                    Accessible.name: qsTr("Close")
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        text: root.saved.title
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: root.saved.subtitle.length > 0
                        text: root.saved.subtitle
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                BusyIndicator {
                    running: root.saved.loading
                    visible: running
                    implicitWidth: 16
                    implicitHeight: 16
                }
                ToolButton {
                    text: "↻"
                    onClicked: root.saved.refresh()
                    Accessible.name: qsTr("Refresh")
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.saved.model
            reuseItems: true
            cacheBuffer: height * 2
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            onContentYChanged: {
                if (count > 0 && !root.saved.exhausted
                    && indexAt(contentX, contentY + height) >= count - 10) {
                    root.saved.loadOlder()
                }
            }

            delegate: StatusRow {
                onOpenRequested: (id) => root.openStatus(id)
                onFavouriteToggled: (row) => root.saved.model.toggleFavourite(row)
                onBookmarkToggled: (row) => root.saved.model.toggleBookmark(row)
                onLinkActivated: (href, kind) => session.activateLink(href, kind)
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: 300
                visible: list.count === 0
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.saved.loading ? qsTr("Loading…")
                        : root.saved.error.length > 0 ? root.saved.error
                        : qsTr("Nothing here yet.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
