// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §7 — groups render as one row with a stacked avatar; filter chips across
// the top, backed by types/exclude_types on the wire. G68 — older pages load
// as the list scrolls; "Mark all as read" and "Refresh" sit beside the chips.
// G15 — rows newer than the read marker are drawn as new, with "You're
// caught up" under the last of them.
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

        // G68 — the next page, ten rows before the end.
        onContentYChanged: {
            if (count > 0 && indexAt(contentX, contentY + height) >= count - 10) {
                root.app.loadOlderNotifications()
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

        delegate: Item {
            id: entry
            required property string summary
            required property string avatarInitials
            required property int    avatarHue
            required property string avatarUrl
            required property string timeAgo
            required property int    groupCount
            required property string statusExcerpt
            required property string statusId
            required property string glyph
            required property string tint
            required property bool   unread
            required property bool   caughtUpAbove

            readonly property int dividerHeight: entry.caughtUpAbove ? caughtUp.implicitHeight : 0
            width: list.width
            implicitHeight: body.implicitHeight + Theme.s3 * 2 + entry.dividerHeight
            Accessible.role: Accessible.ListItem
            Accessible.name: entry.unread ? qsTr("New") + ", " + entry.summary : entry.summary

            RowLayout {
                id: caughtUp
                visible: entry.caughtUpAbove
                anchors { left: parent.left; right: parent.right; top: parent.top
                          leftMargin: Theme.s3; rightMargin: Theme.s3 }
                spacing: Theme.s2
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
                Text {
                    topPadding: Theme.s2
                    bottomPadding: Theme.s2
                    text: qsTr("You're caught up")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
            }

            Rectangle {
                anchors { fill: parent; topMargin: entry.dividerHeight }
                // A new one is tinted, lightly, as Android draws it.
                color: rowHover.hovered ? Theme.surface
                     : entry.unread ? Theme.translucent(Theme.accent, 0.06) : "transparent"
            }
            HoverHandler { id: rowHover }
            TapHandler {
                onTapped: if (entry.statusId.length > 0) root.openStatus(entry.statusId)
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }

            RowLayout {
                id: body
                anchors { fill: parent; margins: Theme.s3
                          topMargin: Theme.s3 + entry.dividerHeight }
                spacing: Theme.s3

                Text {
                    Layout.alignment: Qt.AlignTop
                    text: entry.glyph
                    font.pointSize: Theme.footnote
                    color: entry.tint === "favourite" ? Theme.favourite
                         : entry.tint === "boost"     ? Theme.boost
                         : entry.tint === "accent"    ? Theme.accent
                                                      : Theme.tertiaryLabel
                }

                Avatar {
                    Layout.alignment: Qt.AlignTop
                    initials: entry.avatarInitials
                    hue: entry.avatarHue
                    source: entry.avatarUrl
                    size: 30
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        Text {
                            Layout.fillWidth: true
                            text: entry.summary
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.weight: entry.unread ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                            wrapMode: Text.Wrap
                        }
                        Text {
                            text: entry.timeAgo
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: entry.statusExcerpt.length > 0
                        text: entry.statusExcerpt
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        // 05 §11 — designed, not a spinner.
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Theme.s6
            visible: list.count === 0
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
