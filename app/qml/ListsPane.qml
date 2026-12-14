// SPDX-License-Identifier: MIT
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
                placeholderText: qsTr("New list name")
                onAccepted: if (text.trim().length > 0) {
                    root.lists.create(text)
                    clear()
                }
                color: Theme.label
                font.pointSize: Theme.footnote
                background: Rectangle { radius: 6; color: Theme.surfaceRaised }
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
            clip: true
            model: root.lists
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row
                required property int index
                required property string listId
                required property string title

                width: list.width
                implicitHeight: 44
                color: hover.hovered ? Theme.surfaceRaised : "transparent"

                Accessible.role: Accessible.Button
                Accessible.name: row.title

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.openList(row.listId, row.title) }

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
                        text: row.title
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        text: "✕"
                        contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                        onClicked: confirmDelete.openFor(row.index, row.title)
                        Accessible.name: qsTr("Delete list")
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                width: 260
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0 && !root.lists.loading
                // 02 §3 — a server without the routes is not broken. But
                // "this server doesn't support lists" is a claim about a
                // server, and there isn't one until we are signed in to it.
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
        title: qsTr("Delete “%1”?").arg(confirmDelete.listTitle)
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
}
