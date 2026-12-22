// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G30 — under the post a thread is about: when it was written, with what,
// whether it was edited since (a click shows the versions, G37), who liked
// and boosted it (a click lists them, G38), and a field to reply in without
// opening the composer.
ColumnLayout {
    id: root

    required property var app
    required property string statusId
    required property string authorName
    required property string createdAtText
    required property string application
    required property string applicationUrl
    required property string editedAtText
    required property int favouritesNumber
    required property int reblogsNumber

    spacing: Theme.s2

    // The moment, the app and a later edit, on one line where they fit.
    Flow {
        Layout.fillWidth: true
        spacing: Theme.s2
        Text {
            textFormat: Text.PlainText
            text: root.createdAtText
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
        Text {
            visible: root.application.length > 0
            textFormat: Text.PlainText
            text: root.application
            color: root.applicationUrl.length > 0 ? Theme.secondaryLabel : Theme.tertiaryLabel
            font.pointSize: Theme.caption
            font.underline: appHover.hovered && root.applicationUrl.length > 0
            HoverHandler {
                id: appHover
                enabled: root.applicationUrl.length > 0
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                enabled: root.applicationUrl.length > 0
                onTapped: root.app.openLinkInBrowser(root.applicationUrl)
            }
        }
        Text {
            visible: root.editedAtText.length > 0
            textFormat: Text.PlainText
            text: root.editedAtText
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            font.underline: editHover.hovered
            Accessible.role: Accessible.Link
            Accessible.name: root.editedAtText
            Accessible.description: qsTr("Shows the edit history")
            Accessible.onPressAction: root.app.openEditHistory(root.statusId)
            HoverHandler { id: editHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.app.openEditHistory(root.statusId) }
        }
    }

    // The web app's words; each opens the people behind the number.
    Flow {
        Layout.fillWidth: true
        spacing: Theme.s3
        visible: root.favouritesNumber > 0 || root.reblogsNumber > 0
        Text {
            visible: root.favouritesNumber > 0
            textFormat: Text.PlainText
            text: qsTr("Liked by %n person(s)", "", root.favouritesNumber)
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            font.underline: likedHover.hovered
            Accessible.role: Accessible.Link
            Accessible.name: text
            Accessible.onPressAction: root.app.openInteractions(root.statusId, "favourites")
            HoverHandler { id: likedHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.app.openInteractions(root.statusId, "favourites") }
        }
        Text {
            visible: root.reblogsNumber > 0
            textFormat: Text.PlainText
            text: qsTr("Boosted by %n person(s)", "", root.reblogsNumber)
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            font.underline: boostedHover.hovered
            Accessible.role: Accessible.Link
            Accessible.name: text
            Accessible.onPressAction: root.app.openInteractions(root.statusId, "boosts")
            HoverHandler { id: boostedHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.app.openInteractions(root.statusId, "boosts") }
        }
    }

    // The reply field: words only. A picture, a poll or a warning is what
    // the composer is for, and the button beside the field opens it with
    // what was typed, addressed.
    ColumnLayout {
        id: replyBox
        Layout.fillWidth: true
        Layout.topMargin: Theme.s1
        visible: root.app.signedIn
        spacing: Theme.s1

        property string error: ""
        readonly property int remaining:
            root.app.quickReplyRemaining(root.statusId, field.text)
        readonly property bool canSend: field.text.trim().length > 0
                                        && replyBox.remaining >= 0
                                        && !root.app.quickReplySending

        function send() {
            if (replyBox.canSend) {
                replyBox.error = ""
                root.app.sendQuickReply(root.statusId, field.text)
            }
        }

        Connections {
            target: root.app
            function onQuickReplySent(statusId) {
                if (statusId === root.statusId) {
                    field.text = ""
                    replyBox.error = ""
                }
            }
            function onQuickReplyFailed(message) { replyBox.error = message }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.min(field.implicitHeight, 120) + 2
            radius: Theme.radius
            color: Theme.background
            border.width: 1
            border.color: field.activeFocus ? Theme.accent : Theme.separator

            ScrollView {
                anchors.fill: parent
                anchors.margins: 1
                TextArea {
                    verticalAlignment: TextEdit.AlignTop
                    id: field
                    wrapMode: TextEdit.Wrap
                    placeholderText: qsTr("Write a reply…")
                    font.pointSize: Theme.footnote
                    color: Theme.label
                    enabled: !root.app.quickReplySending
                    background: null
                    Accessible.name: qsTr("Reply to %1").arg(root.authorName)
                    // Return is a new line; Ctrl+Return sends, as in the
                    // composer.
                    Keys.onPressed: (event) => {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                            && (event.modifiers & Qt.ControlModifier)) {
                            replyBox.send()
                            event.accepted = true
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                visible: replyBox.error.length > 0
                textFormat: Text.PlainText
                text: replyBox.error
                color: Theme.destructive
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            Item { Layout.fillWidth: true; visible: replyBox.error.length === 0 }
            // The count only near the limit, where it tells the writer
            // something.
            Text {
                visible: replyBox.remaining <= 50
                textFormat: Text.PlainText
                text: replyBox.remaining
                color: replyBox.remaining < 0 ? Theme.destructive : Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
            Button {
                flat: true
                text: qsTr("Open in composer")
                font.pointSize: Theme.caption
                onClicked: {
                    root.app.expandQuickReply(root.statusId, field.text)
                    field.text = ""
                }
            }
            Button {
                text: root.app.quickReplySending ? qsTr("Sending…") : qsTr("Reply")
                enabled: replyBox.canSend
                font.pointSize: Theme.caption
                onClicked: replyBox.send()
            }
        }
    }
}
