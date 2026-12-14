// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §7 — groups render as one row with a stacked avatar; filter chips across
// the top, backed by types/exclude_types on the wire. G68 — older pages load
// as the list scrolls; "Mark all as read" and "Refresh" sit beside the chips.
// G15 — rows newer than the read marker are drawn as new, with "You're
// caught up" under the last of them. G67 — day sections, the person behind
// each row, everyone in a group, Mute conversation; G64 — follow requests at
// the top. The row itself is NotificationRow, which the tray popover draws too.
ColumnLayout {
    id: root
    spacing: 0
    signal openStatus(string id)
    readonly property var app: session
    readonly property var notes: notificationModel

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Math.max(chips.implicitHeight, actions.implicitHeight) + Theme.s2 * 2
        color: Theme.background
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Theme.separator
        }
        // As Android: the two actions at the trailing edge, small and quiet.
        Row {
            id: actions
            anchors { right: parent.right; top: parent.top; margins: Theme.s2
                      rightMargin: Theme.s3 }
            spacing: Theme.s1
            ToolButton {
                // A filtered list has not shown everything, so it cannot
                // mark everything read.
                visible: root.notes.filter === "All" && list.count > 0
                text: qsTr("Mark all as read")
                font.pointSize: Theme.caption
                implicitHeight: 22
                onClicked: root.app.markNotificationsRead()
            }
            ToolButton {
                text: qsTr("Refresh")
                font.pointSize: Theme.caption
                implicitHeight: 22
                onClicked: root.app.refreshNotifications()
            }
        }
        Flow {
            id: chips
            anchors { left: parent.left; top: parent.top; right: actions.left
                      margins: Theme.s2; leftMargin: Theme.s3 }
            spacing: Theme.s1
            Repeater {
                model: ["All", "Mentions", "Boosts", "Favourites", "Follows",
                        "Polls", "Edits"]
                delegate: Rectangle {
                    id: chip
                    required property string modelData
                    height: 22
                    width: chipText.implicitWidth + Theme.s3
                    radius: 11
                    color: root.notes.filter === chip.modelData
                           ? Theme.accentMuted
                           : (chipHover.hovered ? Theme.surfaceRaised : "transparent")
                    border.width: root.notes.filter === chip.modelData ? 0 : 1
                    border.color: Theme.separator
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: chip.modelData
                        color: root.notes.filter === chip.modelData
                               ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                    HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            root.notes.filter = chip.modelData
                            root.app.refreshNotifications()
                        }
                    }
                }
            }
        }
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.notes
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        /// The top is in view: rows arriving above are shown, not slid in
        /// over the reader's head (finding 14; the same rule as My Feed).
        readonly property bool atTop: list.contentY <= list.originY + 4
        property bool wasAtTop: true
        onCountChanged: if (list.wasAtTop) list.positionViewAtBeginning()

        // G68 — the next page, ten rows before the end.
        onContentYChanged: {
            list.wasAtTop = list.atTop
            if (count > 0 && indexAt(contentX, contentY + height) >= count - 10) {
                root.app.loadOlderNotifications()
            }
        }

        // G64 — the requests wait at the top, on All and on Follows.
        header: Item {
            width: list.width
            readonly property bool shown: (root.app.followRequestCount > 0
                                           || root.app.followRequests.error.length > 0)
                                          && (root.notes.filter === "All"
                                              || root.notes.filter === "Follows")
            height: shown ? requests.implicitHeight : 0
            visible: shown
            // Growing moves the view's origin, which can read as having
            // scrolled away; a reader still at the first row is at the top.
            onHeightChanged: {
                if (list.wasAtTop || list.indexAt(list.contentX, list.contentY + 1) <= 0) {
                    list.positionViewAtBeginning()
                }
            }
            FollowRequestsSection {
                id: requests
                width: parent.width
                app: root.app
            }
        }

        footer: Item {
            width: list.width
            height: root.app.notificationsLoading ? 36 : 0
            visible: root.app.notificationsLoading
            Text {
                anchors.centerIn: parent
                text: qsTr("Loading older activities")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
        }

        // G67 — the web app's day sections: Today, This week, Earlier.
        section.property: "day"
        section.delegate: Item {
            id: dayHeader
            required property string section
            width: list.width
            implicitHeight: dayText.implicitHeight + Theme.s2 * 2
            Text {
                id: dayText
                anchors { left: parent.left; verticalCenter: parent.verticalCenter
                          leftMargin: Theme.s4 }
                text: dayHeader.section
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: dayHeader.section
            }
        }

        delegate: NotificationRow {
            width: list.width
            onOpenStatus: (id) => root.openStatus(id)
            onOpenProfile: (id) => root.app.openProfile(id)
            onOpenGroup: (key) => root.app.openGroupAccounts(key)
            onMuteToggled: (id) => root.app.toggleMuteConversation(id)
        }

        // 05 §11 — designed, not a spinner.
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Theme.s6
            visible: list.count === 0 && root.app.followRequestCount === 0
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.app.signedIn ? qsTr("Nothing here yet")
                                       : qsTr("Sign in to see your activities")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
    }
}
