// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §10 — the list catalogue. Opening one hands its id to the saved-feed
// pane, which pages it exactly as any other timeline.
Item {
    id: root

    readonly property var lists: session.lists

    signal openList(string listId, string title)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s3
            spacing: Theme.s2

            TextField {
                id: newListField
                Layout.fillWidth: true
                Accessible.name: placeholderText
                placeholderText: qsTr("New list name")
                onAccepted: if (text.trim().length > 0) {
                    root.lists.create(text)
                    clear()
                }
                font.pointSize: Theme.footnote
            }
            Button {
                text: qsTr("Create")
                enabled: newListField.text.trim().length > 0
                onClicked: {
                    root.lists.create(newListField.text)
                    newListField.clear()
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.bottomMargin: tagsSection.visible ? tagsSection.height + Theme.s3 * 2 : 0
            clip: true
            model: root.lists
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row
                required property int index
                required property string listId
                required property string title
                required property string repliesPolicy
                required property bool exclusive

                width: list.width
                implicitHeight: 44
                color: hover.hovered ? Theme.surfaceRaised : "transparent"

                Accessible.role: Accessible.Button
                Accessible.name: row.title

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.openList(row.listId, row.title) }
                KeyboardPress { onPressed: root.openList(row.listId, row.title) }

                Rectangle {
                    anchors { left: parent.left; right: parent.right
                              bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }

                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s4
                              rightMargin: Theme.s3 }
                    spacing: Theme.s2
                    Icon {
                        name: "lists"
                        fallback: "☰"
                        color: Theme.tertiaryLabel
                        size: 14
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: row.title
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                    }
                    // G76 — its name, whose replies show, whether it leaves
                    // My Feed, and who is on it.
                    ToolButton {
                        text: qsTr("Edit")
                        contentItem: Icon { name: "edit"; fallback: "✎"; size: 16; color: Theme.label }
                        onClicked: editList.openFor(row.index, row.listId, row.title, row.repliesPolicy,
                                                    row.exclusive)
                        Accessible.name: qsTr("Edit list")
                        ToolTip.text: Accessible.name
                        ToolTip.visible: hovered
                    }
                    ToolButton {
                        text: "✕"
                        contentItem: Icon { name: "trash"; fallback: "✕"; size: 16; color: Theme.label }
                        onClicked: confirmDelete.openFor(row.index, row.title)
                        Accessible.name: qsTr("Delete list")
                    }
                }
            }

            ListState {
                id: failure
                anchors.centerIn: parent
                width: 260
                visible: list.count === 0 && failed
                loading: root.lists.loading
                error: root.lists.error
                onRetry: root.lists.refresh()
            }
            Text {
                anchors.centerIn: parent
                width: 260
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0 && !root.lists.loading && !failure.failed
                // 02 §3 — a server without the routes is not broken. But
                // "this server doesn't support lists" is a claim about a
                // server, and there isn't one until we are signed in to it.
                textFormat: Text.PlainText
                text: !session.signedIn
                      ? qsTr("Sign in to use lists.")
                      : !root.lists.available
                      ? qsTr("This server doesn't support lists.")
                      : qsTr("No lists yet. A list is a timeline of just the "
                             + "people you put in it.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
    }

    Dialog {
        id: confirmDelete
        property int row: -1
        property string listTitle: ""

        function openFor(index, title) {
            confirmDelete.row = index
            confirmDelete.listTitle = title
            confirmDelete.open()
        }

        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Delete “%1”?").arg(Theme.plain(confirmDelete.listTitle))
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: root.lists.remove(confirmDelete.row)

        Text {
            text: qsTr("The list goes away. Nobody is unfollowed.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    Component.onCompleted: root.lists.refresh()

    // G75 — the hashtags the reader follows, under the lists.
    ColumnLayout {
        id: tagsSection
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  margins: Theme.s3 }
        visible: session.signedIn && session.followedTags.length > 0
        spacing: Theme.s1
        Text {
            text: qsTr("Followed hashtags")
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            font.bold: true
        }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s1
            Repeater {
                model: session.followedTags
                delegate: Button {
                    required property string modelData
                    text: Theme.plain("#" + modelData)
                    flat: true
                    font.pointSize: Theme.footnote
                    onClicked: session.openHashtag(modelData)
                }
            }
        }
    }

    Dialog {
        id: editList
        property int row: -1
        property string listId: ""
        anchors.centerIn: parent
        width: Math.min(root.width - 24, 440)
        modal: true
        title: qsTr("Edit list")
        standardButtons: Dialog.Cancel | Dialog.Save
        function openFor(row, listId, title, policy, exclusive) {
            editList.row = row
            editList.listId = listId
            titleField.text = title
            policyBox.currentIndex = Math.max(0, policyBox.codes.indexOf(policy))
            exclusiveBox.checked = exclusive
            memberSearch.clear()
            root.lists.loadMembers(listId)
            editList.open()
        }
        onAccepted: root.lists.update(editList.row, titleField.text, policyBox.codes[policyBox.currentIndex],
                                      exclusiveBox.checked)
        ColumnLayout {
            width: editList.availableWidth
            spacing: Theme.s2
            TextField { id: titleField; Layout.fillWidth: true; Accessible.name: placeholderText; placeholderText: qsTr("Name") }
            Text { text: qsTr("Show replies"); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
            ComboBox {
                id: policyBox
                Accessible.name: qsTr("Show replies")
                Layout.fillWidth: true
                readonly property var codes: ["followed", "list", "none"]
                model: [qsTr("To anyone you follow"), qsTr("To members of the list"), qsTr("To no one")]
            }
            CheckBox {
                id: exclusiveBox
                text: qsTr("Hide these posts from My Feed")
            }
            Text { text: qsTr("Members"); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
            TextField {
                id: memberSearch
                Layout.fillWidth: true
                Accessible.name: placeholderText
                placeholderText: qsTr("Add someone you follow…")
                onTextEdited: searchTimer.restart()
                Timer { id: searchTimer; interval: 250; onTriggered: root.lists.searchFollowing(memberSearch.text) }
            }
            Repeater {
                model: memberSearch.text.length > 0 ? root.lists.memberSearch : []
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.name + "  " + modelData.handle
                           color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                    Button { text: qsTr("Add"); flat: true
                             onClicked: { root.lists.addMember(editList.listId, modelData.id); memberSearch.clear() } }
                }
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 200)
                clip: true
                model: root.lists.members
                delegate: RowLayout {
                    required property string accountId
                    required property string displayName
                    required property string handle
                    width: ListView.view.width
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: displayName + "  " + handle
                           color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                    Button { text: qsTr("Remove"); flat: true
                             onClicked: root.lists.removeMember(editList.listId, accountId) }
                }
            }
        }
    }
}
