// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §6 — one row for a person, wherever a person is listed. Followers,
// following, search results, blocks, mutes and suggestions all draw this, so
// a person looks the same everywhere and a change lands in one file.
Rectangle {
    id: root

    required property int index
    required property string accountId
    required property string displayName
    required property string handle
    required property string avatarUrl
    required property string avatarInitials
    required property int avatarHue
    required property string notePlain
    required property bool locked
    required property bool bot
    required property bool following
    required property bool followedBy
    required property bool requested
    required property bool blocking
    required property bool relationshipKnown

    /// Set false on lists where the action would be wrong — a blocked-accounts
    /// list offers Unblock, not Follow.
    property bool showFollowButton: true
    property string actionText: ""
    /// A second answer beside the first — Reject beside Accept on a follow
    /// request (G64).
    property string secondaryActionText: ""

    signal openRequested(string accountId)
    signal followToggled(int row)
    signal actionTriggered(int row)
    signal secondaryActionTriggered(int row)

    implicitHeight: layout.implicitHeight + Theme.s3 * 2
    color: hover.hovered ? Theme.surfaceRaised : "transparent"

    Accessible.role: Accessible.Button
    Accessible.name: root.displayName + " " + root.handle

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.openRequested(root.accountId) }
    KeyboardPress { onPressed: root.openRequested(root.accountId) }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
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
            initials: root.avatarInitials
            hue: root.avatarHue
            source: root.avatarUrl
            size: 40
            Layout.alignment: Qt.AlignTop
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s1
                // Takes the room its name needs and no more, and gives way
                // (elided) when the row is narrow. Its width is the name's
                // own, capped by the row: a maximum taken from the row's
                // width made the row lay itself out again, and again
                // (finding 6).
                Text {
                    id: nameText
                    textFormat: Text.PlainText
                    text: root.displayName
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.preferredWidth: nameMetrics.advanceWidth
                    Layout.maximumWidth: nameMetrics.advanceWidth + 1
                    TextMetrics {
                        id: nameMetrics
                        font: nameText.font
                        text: nameText.text
                    }
                }
                // 05 §6 — a locked account and a bot are both facts a reader
                // acts on, so both are marked rather than only styled.
                Icon {
                    visible: root.locked
                    name: "lock"
                    fallback: "⚿"
                    color: Theme.tertiaryLabel
                    size: 14
                }
                Rectangle {
                    visible: root.bot
                    implicitWidth: botText.implicitWidth + 8
                    implicitHeight: 14
                    radius: 3
                    color: Theme.surfaceRaised
                    Text {
                        id: botText
                        anchors.centerIn: parent
                        text: qsTr("BOT")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption * 0.85
                        font.bold: true
                    }
                }
                Item { Layout.fillWidth: true }
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.handle
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }

            // 05 §6 — "Follows you" is shown because it changes how a person
            // reads everything else in the row.
            Text {
                visible: root.followedBy && root.relationshipKnown
                text: qsTr("Follows you")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
            }

            Text {
                Layout.fillWidth: true
                visible: root.notePlain.length > 0
                textFormat: Text.PlainText
                text: root.notePlain
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }

        Button {
            Layout.alignment: Qt.AlignTop
            visible: root.showFollowButton && root.relationshipKnown && !root.blocking
            text: root.requested ? qsTr("Requested")
                : root.following ? qsTr("Following")
                : root.locked    ? qsTr("Request")
                                 : qsTr("Follow")
            onClicked: root.followToggled(root.index)
        }

        Button {
            Layout.alignment: Qt.AlignTop
            visible: root.actionText.length > 0
            text: root.actionText
            onClicked: root.actionTriggered(root.index)
        }

        Button {
            Layout.alignment: Qt.AlignTop
            visible: root.secondaryActionText.length > 0
            text: root.secondaryActionText
            flat: true
            onClicked: root.secondaryActionTriggered(root.index)
        }
    }
}
