// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// 05 §10 — bookmarks, favourites, a hashtag and a list are one pane, because
// they are one thing: a paged list of statuses with a title. The subtitle is
// where the difference that matters is stated — a bookmark is private and a
// favourite is not.
Item {
    id: root
    /// GNOME: room for the window buttons at the header's end.
    property int trailingInset: 0
    /// Room for them at its start, where no sidebar is beside it.
    property int leadingInset: 0
    function focusList() { list.forceActiveFocus() }
    /// G75 — the feed is a hashtag's.
    readonly property bool isTag: root.saved.title.startsWith("#")
                                  && session.currentTag.name !== undefined
                                  && root.saved.title.substring(1).toLowerCase()
                                     === String(session.currentTag.name).toLowerCase()

    /// The detail column's feed, or (G26) a pinned feed in the main column.
    property var saved: session.saved
    property bool pinned: false

    signal openStatus(string statusId)
    signal openMedia(var attachments, int index, string author)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.max(Theme.headerHeight, header.implicitHeight + Theme.s3 * 2)
            color: Theme.background
            HeaderBarArea { anchors.fill: parent }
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
                    leftMargin: Theme.s3 + root.leadingInset
                    rightMargin: Theme.s3 + root.trailingInset
                }
                spacing: Theme.s2

                ToolButton {
                    visible: !root.pinned
                    text: "‹"
                    contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                    onClicked: root.saved.close()
                    Accessible.name: qsTr("Close")
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.saved.title
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    // G75 — a hashtag says how much it is used.
                    Text {
                        Layout.fillWidth: true
                        visible: root.isTag && session.currentTag.uses !== undefined
                        textFormat: Text.PlainText
                        text: qsTr("%1 posts by %2 people in the last days")
                              .arg(session.currentTag.uses).arg(session.currentTag.people)
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: root.saved.subtitle.length > 0 && !root.isTag
                        textFormat: Text.PlainText
                        text: root.saved.subtitle
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Button {
                    visible: root.isTag && session.signedIn
                    text: session.currentTag.following ? qsTr("Following") : qsTr("Follow")
                    highlighted: !session.currentTag.following
                    onClicked: session.followTag(session.currentTag.name, !session.currentTag.following)
                    Accessible.name: session.currentTag.following
                                     ? qsTr("Unfollow #%1").arg(session.currentTag.name)
                                     : qsTr("Follow #%1").arg(session.currentTag.name)
                }
                BusyIndicator {
                    running: root.saved.loading
                    visible: running
                    implicitWidth: 16
                    implicitHeight: 16
                }
                ToolButton {
                    text: "↻"
                    contentItem: Icon { name: "refresh"; fallback: "↻"; size: 16; color: Theme.label }
                    onClicked: root.saved.refresh()
                    Accessible.name: qsTr("Refresh")
                }
            }
        }

        ListView {
            id: list

            // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.

            activeFocusOnTab: true

            currentIndex: -1

            Keys.onPressed: (event) => { if (ListKeys.handle(list, event, session)) event.accepted = true }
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
                onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: 300
                visible: list.count === 0
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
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
