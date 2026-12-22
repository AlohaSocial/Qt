// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One activity. 05 §7 / 09 §4 — the same row in Activities and in the tray
// popover, so there is one notification surface and not two that disagree.
// G67 — the avatar opens the person; the row opens the post, or the person
// where there is no post; a group offers everyone in it; a mention's
// conversation can be muted from the row's menu (right-click, or "⋯").
Item {
    id: entry

    required property string summary
    required property string avatarInitials
    required property int    avatarHue
    required property string avatarUrl
    required property string timeAgo
    required property string statusExcerpt
    required property string statusId
    required property string glyph
    required property string tint
    required property bool   unread
    required property bool   caughtUpAbove
    required property string accountId
    required property string opens
    required property bool   canMute
    required property bool   muted
    required property string groupKey
    required property int    others
    required property string kind
    required property string authorName
    required property string answer
    required property var    event

    /// The popover's row: smaller, no divider, no menu.
    property bool compact: false

    signal openStatus(string id)
    signal openProfile(string id)
    signal openGroup(string key)
    signal muteToggled(string statusId)
    /// The ones about no post: "year", "warning", "severed", "report".
    signal openEvent(string kind, var event)
    signal requestAnswered(string accountId, bool accept)

    readonly property int dividerHeight:
        entry.caughtUpAbove && !entry.compact ? caughtUp.implicitHeight : 0
    implicitHeight: body.implicitHeight + (entry.compact ? Theme.s2 : Theme.s3) * 2
                    + entry.dividerHeight
    Accessible.role: Accessible.ListItem
    Accessible.name: entry.unread ? qsTr("New") + ", " + entry.summary : entry.summary

    function open() {
        if (entry.opens === "status") {
            entry.openStatus(entry.statusId)
        } else if (entry.opens === "profile") {
            entry.openProfile(entry.accountId)
        } else if (entry.opens.length > 0) {
            entry.openEvent(entry.opens, entry.event)
        }
    }

    RowLayout {
        id: caughtUp
        visible: entry.dividerHeight > 0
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
             : entry.unread && !entry.compact ? Theme.translucent(Theme.accent, 0.06)
                                              : "transparent"
    }
    HoverHandler {
        id: rowHover
        cursorShape: entry.opens.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
    TapHandler { onTapped: entry.open() }
    KeyboardPress {
        id: press
        enabled: entry.opens.length > 0
        hasMenu: entry.canMute && !entry.compact
        onPressed: entry.open()
        onMenuRequested: rowMenu.popup(entry, 0, entry.height)
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        enabled: entry.canMute && !entry.compact
        onTapped: rowMenu.popup()
    }
    Rectangle {
        visible: !entry.compact
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    Menu {
        id: rowMenu
        MenuItem {
            text: entry.muted ? qsTr("Unmute conversation") : qsTr("Mute conversation")
            onTriggered: entry.muteToggled(entry.statusId)
        }
    }

    RowLayout {
        id: body
        anchors { fill: parent; margins: entry.compact ? Theme.s2 : Theme.s3
                  topMargin: (entry.compact ? Theme.s2 : Theme.s3) + entry.dividerHeight }
        spacing: entry.compact ? Theme.s2 : Theme.s3

        Text {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 16
            horizontalAlignment: Text.AlignHCenter
            visible: !entry.compact
            textFormat: Text.PlainText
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
            size: entry.compact ? 24 : 30
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Open profile")
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            TapHandler {
                // Taken whole, so the row's own tap does not also fire.
                gesturePolicy: TapHandler.ReleaseWithinBounds
                enabled: entry.accountId.length > 0
                onTapped: entry.openProfile(entry.accountId)
            }
            KeyboardPress { enabled: entry.accountId.length > 0; onPressed: entry.openProfile(entry.accountId) }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: entry.summary
                    color: Theme.label
                    font.pointSize: entry.compact ? Theme.caption : Theme.footnote
                    font.weight: entry.unread && !entry.compact ? Font.DemiBold : Font.Normal
                    elide: Text.ElideRight
                    wrapMode: entry.compact ? Text.NoWrap : Text.Wrap
                    maximumLineCount: entry.compact ? 1 : 3
                }
                Text {
                    textFormat: Text.PlainText
                    text: entry.timeAgo
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
                // "⋯" — the menu, for a pointer without a second button.
                ToolButton {
                    visible: entry.canMute && !entry.compact && (rowHover.hovered || press.active || activeFocus)
                    text: "⋯"
                    contentItem: Icon { name: "more"; fallback: "⋯"; size: 16; color: Theme.label }
                    font.pointSize: Theme.caption
                    implicitHeight: 18
                    implicitWidth: 22
                    onClicked: rowMenu.popup()
                    Accessible.name: qsTr("More")
                }
            }
            Text {
                Layout.fillWidth: true
                visible: entry.statusExcerpt.length > 0
                textFormat: Text.PlainText
                text: entry.statusExcerpt
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
            }
            // A request is answered where it is read. Text buttons, not
            // filled ones: it is one activity among many.
            RowLayout {
                visible: entry.kind === "follow_request"
                spacing: Theme.s1
                Text {
                    visible: entry.answer === "accepted" || entry.answer === "declined"
                    text: entry.answer === "accepted" ? "✓ " + qsTr("Accepted") : "✕ " + qsTr("Declined")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                component AnswerButton: ToolButton {
                    visible: entry.answer === "" || entry.answer === "sending"
                    enabled: entry.answer === ""
                    font.pointSize: Theme.caption
                    font.weight: Font.DemiBold
                }
                AnswerButton {
                    text: qsTr("Accept")
                    Layout.leftMargin: -leftPadding
                    palette.buttonText: Theme.accent
                    Accessible.name: qsTr("Accept %1").arg(entry.authorName)
                    onClicked: entry.requestAnswered(entry.accountId, true)
                }
                AnswerButton {
                    text: qsTr("Decline")
                    palette.buttonText: Theme.secondaryLabel
                    Accessible.name: qsTr("Decline %1").arg(entry.authorName)
                    onClicked: entry.requestAnswered(entry.accountId, false)
                }
            }
            // G67 — Android's "Show all 4 others": everyone in the group.
            Text {
                textFormat: Text.PlainText
                visible: entry.groupKey.length > 0 && entry.others > 0 && !entry.compact
                text: Theme.showCounts ? qsTr("Show all %n others", "", entry.others) : qsTr("Show everyone")
                color: groupHover.hovered ? Theme.label : Theme.secondaryLabel
                font.underline: groupHover.hovered
                font.pointSize: Theme.caption
                Accessible.role: Accessible.Link
                Accessible.name: text
                HoverHandler { id: groupHover; cursorShape: Qt.PointingHandCursor }
                KeyboardPress { clicks: true; onPressed: entry.openGroup(entry.groupKey) }
            }
        }
    }
}
