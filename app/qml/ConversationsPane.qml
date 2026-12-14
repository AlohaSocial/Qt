// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §12 — the direct-message inbox. The banner at the top is not decoration:
// a list of conversations drawn like a messaging app implies encryption, and
// these are ordinary posts with a restricted audience on someone else's
// server.
Item {
    id: root

    readonly property var conversations: session.conversations

    signal openStatus(string statusId)
    signal replyTo(string handles)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: banner.implicitHeight + Theme.s3 * 2
            color: Theme.accentMuted
            Text {
                id: banner
                anchors { fill: parent; margins: Theme.s3 }
                text: qsTr("These are not encrypted. Your server's "
                           + "administrators, and the administrators of "
                           + "everyone you write to, can read them.")
                color: Theme.label
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.conversations
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row
                required property int index
                required property string participants
                required property string participantHandles
                required property string avatarInitials
                required property int avatarHue
                required property string avatarUrl
                required property string lastMessage
                required property string lastStatusId
                required property string timeAgo
                required property bool unread

                width: list.width
                implicitHeight: layout.implicitHeight + Theme.s3 * 2
                color: hover.hovered ? Theme.surfaceRaised : "transparent"

                Accessible.role: Accessible.Button
                Accessible.name: row.participants + ", " + row.lastMessage

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        root.conversations.markRead(row.index)
                        if (row.lastStatusId.length > 0) {
                            root.openStatus(row.lastStatusId)
                        }
                    }
                }

                Rectangle {
                    anchors { left: parent.left; right: parent.right
                              bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }

                // The unread marker is a bar rather than a dot: at caption
                // size a dot is below the 3:1 non-text contrast threshold
                // against either background.
                Rectangle {
                    anchors { left: parent.left; top: parent.top
                              bottom: parent.bottom }
                    width: 3
                    color: Theme.accent
                    visible: row.unread
                }

                RowLayout {
                    id: layout
                    anchors {
                        fill: parent
                        leftMargin: Theme.s4
                        rightMargin: Theme.s4
                        topMargin: Theme.s3
                        bottomMargin: Theme.s3
                    }
                    spacing: Theme.s3

                    Avatar {
                        initials: row.avatarInitials
                        hue: row.avatarHue
                        source: row.avatarUrl
                        size: 40
                        Layout.alignment: Qt.AlignTop
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.s2
                            Text {
                                Layout.fillWidth: true
                                text: row.participants
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                font.bold: row.unread
                                elide: Text.ElideRight
                            }
                            Text {
                                text: row.timeAgo
                                color: Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: row.lastMessage
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }
                    ToolButton {
                        Layout.alignment: Qt.AlignTop
                        text: "↩"
                        contentItem: Icon { name: "reply"; fallback: "↩"; size: 16; color: Theme.label }
                        onClicked: root.replyTo(row.participantHandles)
                        Accessible.name: qsTr("Reply")
                    }
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: 280
                visible: list.count === 0
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.conversations.loading ? qsTr("Loading…")
                        : root.conversations.error.length > 0
                          ? root.conversations.error
                        : !session.signedIn ? qsTr("Sign in to see your direct messages.")
                        : qsTr("No direct messages.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    Component.onCompleted: root.conversations.refresh()
}
