// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G38 — who liked a post and who boosted it, one list at a time with a
// switch between them, as Apple's sheet has. A person opens their profile.
// G67 — the same list shows everyone in a grouped activity, without the
// switch, under Android's title.
Dialog {
    id: root

    required property var app
    readonly property var people: root.app.interactions
    readonly property bool boosts: root.app.interactionsKind === "boosts"
    readonly property bool group: root.app.interactionsKind === "group"

    modal: true
    title: root.group ? qsTr("Everyone in this activity")
         : root.boosts ? qsTr("Boosted by") : qsTr("Liked by")
    standardButtons: Dialog.Close

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.s2

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            visible: !root.group
            spacing: 0
            Button {
                text: qsTr("Likes")
                checkable: true
                checked: !root.boosts
                flat: root.boosts
                onClicked: root.app.openInteractions(root.app.interactionsStatusId,
                                                     "favourites")
            }
            Button {
                text: qsTr("Boosts")
                checkable: true
                checked: root.boosts
                flat: !root.boosts
                onClicked: root.app.openInteractions(root.app.interactionsStatusId, "boosts")
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.people
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            onContentYChanged: {
                if (list.count > 0
                    && list.indexAt(list.contentX, list.contentY + list.height) >= list.count - 5) {
                    root.people.loadMore()
                }
            }

            delegate: AccountRow {
                width: list.width
                onOpenRequested: (id) => {
                    root.close()
                    root.app.openProfile(id)
                }
                onFollowToggled: (row) => root.people.toggleFollow(row)
            }

            BusyIndicator {
                anchors.centerIn: parent
                visible: root.people.loading && list.count === 0
                running: visible
            }
            Text {
                anchors.centerIn: parent
                width: list.width - Theme.s6
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0 && !root.people.loading
                textFormat: Text.PlainText
                text: root.people.error.length > 0 ? root.people.error
                      : root.boosts ? qsTr("No boosts yet") : qsTr("No likes yet")
                color: root.people.error.length > 0 ? Theme.destructive : Theme.tertiaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
    }
}
