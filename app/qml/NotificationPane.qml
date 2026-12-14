// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §7 — groups render as one row with a stacked avatar; filter chips across
// the top, backed by types/exclude_types on the wire.
ColumnLayout {
    id: root
    spacing: 0
    signal openStatus(string id)

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: chips.implicitHeight + Theme.s2 * 2
        color: Theme.background
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Theme.separator
        }
        Flow {
            id: chips
            anchors { fill: parent; margins: Theme.s2; leftMargin: Theme.s3 }
            spacing: Theme.s1
            Repeater {
                model: ["All", "Mentions", "Boosts", "Favourites", "Follows",
                        "Polls", "Updates"]
                delegate: Rectangle {
                    required property string modelData
                    height: 22
                    width: chipText.implicitWidth + Theme.s3
                    radius: 11
                    color: notificationModel.filter === modelData
                           ? Theme.accentMuted
                           : (chipHover.hovered ? Theme.surfaceRaised : "transparent")
                    border.width: notificationModel.filter === modelData ? 0 : 1
                    border.color: Theme.separator
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: modelData
                        color: notificationModel.filter === modelData
                               ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                    HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            notificationModel.filter = modelData
                            session.refreshNotifications()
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
        model: notificationModel
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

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

            width: list.width
            implicitHeight: body.implicitHeight + Theme.s3 * 2

            Rectangle {
                anchors.fill: parent
                color: rowHover.hovered ? Theme.surface : "transparent"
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
                anchors { fill: parent; margins: Theme.s3 }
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
                text: session.signedIn ? qsTr("Nothing here yet")
                                       : qsTr("Sign in to see your notifications")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
    }
}
