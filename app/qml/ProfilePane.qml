// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §6 — header, relationship, three tabs. The header scrolls with the list
// rather than pinning: a desktop window is tall enough that a sticky header
// costs more than it buys, and the tab bar is what has to stay reachable.
Item {
    id: root

    readonly property var profile: session.profile

    signal openStatus(string statusId)

    // -- The list of people, over the profile when open. 05 §6. -------------
    Item {
        anchors.fill: parent
        visible: !root.profile.peopleOpen

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Back to wherever this was opened from.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                color: Theme.background
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s3
                              rightMargin: Theme.s3 }
                    spacing: Theme.s2
                    ToolButton {
                        text: "‹"
                        onClicked: root.profile.close()
                        Accessible.name: qsTr("Close profile")
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.profile.displayName
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        text: "⋯"
                        onClicked: overflow.open()
                        Accessible.name: qsTr("More actions")

                        Menu {
                            id: overflow
                            MenuItem {
                                text: root.profile.muting ? qsTr("Unmute")
                                                          : qsTr("Mute")
                                enabled: !root.profile.isSelf
                                onTriggered: root.profile.toggleMute()
                            }
                            MenuItem {
                                text: root.profile.blocking ? qsTr("Unblock")
                                                            : qsTr("Block")
                                enabled: !root.profile.isSelf
                                onTriggered: root.profile.toggleBlock()
                            }
                            MenuSeparator {}
                            MenuItem {
                                // 11 §2 — reporting is final from this side,
                                // so the sheet confirms rather than this menu.
                                text: qsTr("Report…")
                                enabled: !root.profile.isSelf
                                onTriggered: session.moderation.beginReport(
                                                 root.profile.accountId,
                                                 root.profile.handle, [])
                            }
                        }
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right
                              bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.profile.timeline
                reuseItems: true
                cacheBuffer: height * 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                onContentYChanged: {
                    if (count > 0
                        && indexAt(contentX, contentY + height) >= count - 10) {
                        root.profile.loadOlder()
                    }
                }

                header: ColumnLayout {
                    width: list.width
                    spacing: 0

                    // 05 §6 — the header image, at a fixed 3:1, cropped.
                    // A profile with no header gets the accent wash rather
                    // than a grey hole.
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: width / 3
                        clip: true
                        color: Theme.accentMuted
                        Image {
                            anchors.fill: parent
                            source: root.profile.headerUrl
                            visible: root.profile.headerUrl.length > 0
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: -32
                        spacing: Theme.s3

                        Avatar {
                            initials: root.profile.avatarInitials
                            hue: root.profile.avatarHue
                            source: root.profile.avatarUrl
                            size: 72
                            border.width: 3
                            border.color: Theme.background
                        }
                        Item { Layout.fillWidth: true }

                        Button {
                            Layout.alignment: Qt.AlignBottom
                            visible: !root.profile.isSelf
                                     && root.profile.relationshipKnown
                                     && session.signedIn
                            text: root.profile.followButtonText
                            highlighted: !root.profile.following
                                         && !root.profile.requested
                                         && !root.profile.blocking
                            onClicked: {
                                // Unfollowing is easy to do by accident on a
                                // button that reads "Following", so it asks.
                                if (root.profile.following) {
                                    unfollowConfirm.open()
                                } else {
                                    root.profile.toggleFollow()
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        text: root.profile.displayName
                        color: Theme.label
                        font.pointSize: Theme.title3
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        spacing: Theme.s2
                        Text {
                            text: root.profile.handle
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                        Text {
                            visible: root.profile.locked
                            text: qsTr("⚿ Requires approval")
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                        Text {
                            visible: root.profile.followedBy
                            text: qsTr("Follows you")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        visible: text.length > 0
                        text: root.profile.noteStyled
                        textFormat: Text.StyledText
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                        onLinkActivated: (link) => session.activateLink(link, "url")
                    }

                    // 05 §6 — the field table. "Verified" is the server's
                    // claim; this app never checks a rel=me itself.
                    Repeater {
                        model: root.profile.fields
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.s4
                            Layout.rightMargin: Theme.s4
                            Layout.topMargin: Theme.s1
                            spacing: Theme.s2
                            Text {
                                Layout.preferredWidth: 90
                                text: modelData.name
                                color: Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.value
                                textFormat: Text.StyledText
                                color: modelData.verified ? Theme.boost : Theme.label
                                font.pointSize: Theme.caption
                                elide: Text.ElideRight
                                onLinkActivated: (link) =>
                                    session.activateLink(link, "url")
                            }
                            Text {
                                visible: modelData.verified
                                text: "✓"
                                color: Theme.boost
                                font.pointSize: Theme.caption
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s3
                        spacing: Theme.s4

                        ProfileCount {
                            value: root.profile.statusesCount
                            label: qsTr("Posts")
                        }
                        ProfileCount {
                            value: root.profile.followingCount
                            label: qsTr("Following")
                            clickable: true
                            onActivated: root.profile.showFollowing()
                        }
                        ProfileCount {
                            value: root.profile.followersCount
                            label: qsTr("Followers")
                            clickable: true
                            onActivated: root.profile.showFollowers()
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: root.profile.joinedText
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                    }

                    TabBar {
                        id: tabs
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.s3
                        currentIndex: root.profile.tab
                        onCurrentIndexChanged: root.profile.tab = currentIndex
                        TabButton { text: qsTr("Posts") }
                        TabButton { text: qsTr("Replies") }
                        TabButton { text: qsTr("Media") }
                    }
                }

                delegate: StatusRow {
                    onOpenRequested: (id) => root.openStatus(id)
                    onFavouriteToggled: (row) =>
                        root.profile.timeline.toggleFavourite(row)
                    onBookmarkToggled: (row) =>
                        root.profile.timeline.toggleBookmark(row)
                    onLinkActivated: (href, kind) => session.activateLink(href, kind)
                }

                // 05 §11 — three designed states, not a spinner.
                ColumnLayout {
                    anchors.centerIn: parent
                    width: 280
                    visible: list.count === 0
                    spacing: Theme.s2
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: root.profile.loading ? qsTr("Loading…")
                            : root.profile.error.length > 0 ? root.profile.error
                            : qsTr("No posts here.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    // -- Followers / following, pushed over the profile. --------------------
    ColumnLayout {
        anchors.fill: parent
        visible: root.profile.peopleOpen
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 40
            color: Theme.background
            RowLayout {
                anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3 }
                spacing: Theme.s2
                ToolButton {
                    text: "‹"
                    onClicked: root.profile.closePeople()
                    Accessible.name: qsTr("Back to profile")
                }
                Text {
                    Layout.fillWidth: true
                    text: root.profile.peopleTitle
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    font.bold: true
                    elide: Text.ElideRight
                }
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
        }

        ListView {
            id: peopleList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.profile.people
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            onContentYChanged: {
                if (count > 0
                    && indexAt(contentX, contentY + height) >= count - 5) {
                    root.profile.people.loadMore()
                }
            }

            delegate: AccountRow {
                width: peopleList.width
                onOpenRequested: (id) => root.profile.openAccount(id)
                onFollowToggled: (row) => root.profile.people.toggleFollow(row)
            }

            Text {
                anchors.centerIn: parent
                visible: peopleList.count === 0 && !root.profile.people.loading
                text: root.profile.people.error.length > 0
                      ? root.profile.people.error
                      : qsTr("Nobody here.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
            }
        }
    }

    Dialog {
        id: unfollowConfirm
        anchors.centerIn: parent
        modal: true
        title: qsTr("Unfollow %1?").arg(root.profile.displayName)
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: root.profile.toggleFollow()
        Text {
            text: qsTr("Their posts will stop appearing in your home timeline.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }
}
