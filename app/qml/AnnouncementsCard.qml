// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G17 — what the server's team announces to everyone, above My Feed, as the
// web app and Apple show it: the unread ones, each with "Got it"; the read
// ones back on "Show read". Reactions as the web app has them.
Rectangle {
    id: root
    required property var announcements
    signal linkActivated(string link)

    visible: root.announcements.count > 0
    implicitHeight: content.implicitHeight + Theme.s3 * 2
    radius: 8
    color: Theme.surface
    border.width: 1
    border.color: Theme.separator
    Accessible.role: Accessible.Grouping
    Accessible.name: title.text

    ColumnLayout {
        id: content
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s2

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            Text {
                id: title
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.announcements.count === 1 ? qsTr("Announcement")
                                                     : qsTr("Announcements")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                font.bold: true
            }
            ToolButton {
                visible: root.announcements.hasRead
                text: root.announcements.showRead ? qsTr("Hide read") : qsTr("Show read")
                font.pointSize: Theme.caption
                onClicked: root.announcements.showRead = !root.announcements.showRead
            }
        }

        Repeater {
            model: root.announcements
            delegate: ColumnLayout {
                id: item
                required property string announcementId
                required property string contentStyled
                required property bool read
                required property string meta
                required property var reactions
                Layout.fillWidth: true
                spacing: Theme.s1

                Text {
                    Layout.fillWidth: true
                    text: item.contentStyled
                    textFormat: Text.StyledText
                    color: item.read ? Theme.secondaryLabel : Theme.label
                    linkColor: Theme.accent
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                    onLinkActivated: (link) => root.linkActivated(link)
                    HoverHandler {
                        cursorShape: parent.hoveredLink.length > 0 ? Qt.PointingHandCursor
                                                                   : Qt.ArrowCursor
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s1
                    Text {
                        visible: text.length > 0
                        textFormat: Text.PlainText
                        text: item.meta.length > 0 && item.read
                              ? qsTr("%1 · Read").arg(item.meta)
                              : item.read ? qsTr("Read") : item.meta
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    Repeater {
                        model: item.reactions
                        delegate: Rectangle {
                            id: chip
                            required property var modelData
                            implicitWidth: chipRow.implicitWidth + Theme.s2
                            implicitHeight: 20
                            radius: 10
                            color: chip.modelData.me ? Theme.accentMuted : "transparent"
                            border.width: chip.modelData.me ? 0 : 1
                            border.color: Theme.separator
                            Row {
                                id: chipRow
                                anchors.centerIn: parent
                                spacing: 3
                                Image {
                                    visible: chip.modelData.url.length > 0
                                    source: chip.modelData.url
                                    width: 14
                                    height: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    visible: chip.modelData.url.length === 0
                                    textFormat: Text.PlainText
                                    text: chip.modelData.name
                                    font.pointSize: Theme.caption
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: chip.modelData.count
                                    color: Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            KeyboardPress {
                                id: press
                                onPressed: root.announcements.toggleReaction(
                                              item.announcementId, chip.modelData.name)
                            }
                            TapHandler {
                                onTapped: press.pressed()
                            }
                            Accessible.role: Accessible.Button
                            Accessible.name: chip.modelData.me
                                             ? qsTr("Remove your %1 reaction").arg(chip.modelData.name)
                                             : qsTr("React with %1").arg(chip.modelData.name)
                        }
                    }
                    ToolButton {
                        text: "+"
                        font.pointSize: Theme.caption
                        implicitHeight: 20
                        Accessible.name: qsTr("Add a reaction")
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Add a reaction")
                        onClicked: reactionMenu.popup()
                        Menu {
                            id: reactionMenu
                            Repeater {
                                model: root.announcements.defaultReactions()
                                delegate: MenuItem {
                                    required property string modelData
                                    text: modelData
                                    onTriggered: root.announcements.toggleReaction(
                                                     item.announcementId, modelData)
                                }
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        visible: !item.read
                        flat: true
                        text: qsTr("Got it")
                        font.pointSize: Theme.caption
                        onClicked: root.announcements.dismiss(item.announcementId)
                    }
                }
            }
        }
    }
}
