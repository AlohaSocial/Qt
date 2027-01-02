// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// 05 §12 — the direct-message inbox. The banner at the top is not decoration:
// a list of conversations drawn like a messaging app implies encryption, and
// these are ordinary posts with a restricted audience on someone else's
// server.
Item {
    id: root

    readonly property var conversations: session.conversations
    readonly property var chat: session.chat
    /// G70 — Unread or All.
    property bool unreadOnly: false

    signal openStatus(string statusId)
    signal replyTo(string handles)
    signal openMedia(var attachments, int index, string author)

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

        // G70 — Unread / All, Mark all read, and a new message.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s2
            visible: !root.chat.open && session.signedIn
            spacing: Theme.s1
            Button { text: qsTr("All"); flat: true; checkable: true; checked: !root.unreadOnly
                     onClicked: root.unreadOnly = false }
            Button { text: qsTr("Unread (%1)").arg(root.conversations.unreadCount); flat: true
                     checkable: true; checked: root.unreadOnly; onClicked: root.unreadOnly = true }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Mark all read"); flat: true
                     enabled: root.conversations.unreadCount > 0
                     onClicked: root.conversations.markAllRead() }
            Button { text: qsTr("New message"); highlighted: true; onClicked: newMessage.openDialog() }
        }

        // G70 — the chat: the conversation's messages, mine on the right,
        // and a box to answer in.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.chat.open
            spacing: 0
            // Pictures and videos dropped anywhere on the conversation.
            DropArea {
                id: chatDrop
                parent: root
                anchors.fill: parent
                enabled: root.chat.open && !root.chat.sending
                keys: ["text/uri-list"]
                onDropped: (drop) => {
                    for (let i = 0; i < drop.urls.length; ++i) {
                        root.chat.attachments.attach(drop.urls[i])
                    }
                    drop.accept()
                }
                Rectangle {
                    anchors.fill: parent
                    visible: chatDrop.containsDrag
                    color: Theme.accentMuted
                    border.color: Theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("Drop to attach")
                        color: Theme.accent
                        font.pointSize: Theme.title3
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Theme.s2
                ToolButton {
                    text: "‹"
                    contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                    Accessible.name: qsTr("Back to messages")
                    onClicked: { root.chat.close(); root.conversations.refresh() }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text { Layout.fillWidth: true; text: root.chat.title; textFormat: Text.PlainText; color: Theme.label
                           font.pointSize: Theme.footnote; font.bold: true; elide: Text.ElideRight }
                    Text { Layout.fillWidth: true; text: root.chat.handles; textFormat: Text.PlainText; color: Theme.tertiaryLabel
                           font.pointSize: Theme.caption; elide: Text.ElideRight }
                }
                // G71 — a Talk call: a room on the Nextcloud underneath, its
                // link sent into the conversation, the call opened.
                Button {
                    visible: session.nextcloud.connected
                    text: qsTr("Start a call")
                    flat: true
                    /// The conversation the call was started from: its link goes
                    /// nowhere else, however long the Nextcloud takes.
                    property int asked: -1
                    enabled: asked < 0
                    onClicked: { asked = root.chat.conversation; session.nextcloud.createTalkRoom(root.chat.title) }
                    id: callButton
                    Connections {
                        target: session.nextcloud
                        function onTalkRoomCreated(link) {
                            if (callButton.asked === root.chat.conversation)
                                root.chat.send(qsTr("Join me in a call: %1").arg(link))
                            callButton.asked = -1
                        }
                        // Said by the session; here it only ends the wait.
                        function onMessage(text) {
                            callButton.asked = -1
                        }
                    }
                }
                BusyIndicator { running: root.chat.loading; visible: running
                                implicitWidth: 18; implicitHeight: 18 }
            }
            ListView {
                id: chatList
                objectName: "conversationMessages"
                Layout.fillWidth: true
                Layout.fillHeight: true
                // In a client-drawn window the resize grip is on top of
                // the rightmost pixels. Keep the actual scrollbar thumb
                // clear of it, where it can be dragged instead of resizing.
                Layout.rightMargin: Theme.headerBar ? Theme.windowResizeGrip : 0
                clip: true
                spacing: Theme.s2
                // Start with the newest index at the bottom instead of jumping
                // across an arbitrarily large variable-height history.
                model: root.chat.messages.slice().reverse()
                verticalLayoutDirection: ListView.BottomToTop
                /// At the newest message until somebody scrolls up: pictures
                /// find their height late, and the tray takes some away.
                property bool atNewest: true
                // Coalesce layout changes into one scroll per frame instead of
                // repeatedly repositioning while the variable-height delegates
                // are being measured. A user scroll always takes precedence.
                function scheduleEnd() {
                    if (visible && count > 0 && atNewest && !moving
                            && !messageScrollBar.pressed && !scrollToEnd.running)
                        scrollToEnd.start()
                }
                Timer {
                    id: scrollToEnd
                    interval: 16
                    onTriggered: {
                        if (!chatList.visible || chatList.count === 0 || !chatList.atNewest
                                || chatList.moving || messageScrollBar.pressed)
                            return
                        // A model change can precede its delegates and the viewport
                        // layout. Settle pending changes before anchoring index 0.
                        chatList.forceLayout()
                        if (!chatList.atYEnd)
                            chatList.positionViewAtBeginning()
                    }
                }
                onModelChanged: scheduleEnd()
                onCountChanged: scheduleEnd()
                onContentHeightChanged: scheduleEnd()
                onOriginYChanged: scheduleEnd()
                onVisibleChanged: scheduleEnd()
                onMovementStarted: atNewest = false
                onMovementEnded: atNewest = atYEnd
                onHeightChanged: scheduleEnd()
                onWidthChanged: scheduleEnd()
                Connections {
                    target: root.chat
                    function onChanged() {
                        if (chatList.shownConversation !== root.chat.conversation) {
                            chatList.shownConversation = root.chat.conversation
                            chatList.atNewest = true
                            chatList.scheduleEnd()
                        }
                    }
                }
                property int shownConversation: -1
                ScrollBar.vertical: ScrollBar {
                    id: messageScrollBar
                    objectName: "conversationMessageScrollBar"
                    // Dragging the scrollbar sets contentY directly, without
                    // necessarily starting Flickable movement.
                    onPressedChanged: chatList.atNewest = !pressed && chatList.atYEnd
                }
                delegate: Item {
                    id: bubble
                    required property var modelData
                    readonly property bool hasMedia: modelData.attachments.length > 0
                    property bool revealed: false
                    width: ListView.view.width
                    implicitHeight: bubbleBox.implicitHeight + Theme.s1
                    Rectangle {
                        id: bubbleBox
                        anchors { right: bubble.modelData.mine ? parent.right : undefined
                                  left: bubble.modelData.mine ? undefined : parent.left
                                  rightMargin: Theme.s3; leftMargin: Theme.s3 }
                        width: Math.min(bubble.width * 0.75,
                                        Math.max(measure.implicitWidth, meta.implicitWidth,
                                                 bubble.hasMedia ? 300 : 0) + Theme.s3 * 2 + 2)
                        // The text's own width, unwrapped: a short message
                        // makes a narrow bubble.
                        Text {
                            id: measure
                            visible: false
                            text: bubble.modelData.styled
                            textFormat: Text.StyledText
                            font.pointSize: Theme.body
                        }
                        implicitHeight: bubbleColumn.implicitHeight + Theme.s2 * 2
                        radius: 14
                        color: bubble.modelData.mine ? Theme.accent : Theme.surfaceRaised
                        ColumnLayout {
                            id: bubbleColumn
                            anchors { fill: parent; margins: Theme.s2; leftMargin: Theme.s3; rightMargin: Theme.s3 }
                            spacing: 2
                            MediaGrid {
                                Layout.fillWidth: true
                                Layout.topMargin: Theme.s1
                                visible: bubble.hasMedia
                                attachments: bubble.modelData.attachments
                                covered: bubble.modelData.sensitive && !settings.alwaysShowSensitiveMedia
                                         && !bubble.revealed
                                onRevealRequested: bubble.revealed = true
                                onOpenRequested: (index) => root.openMedia(bubble.modelData.attachments, index,
                                                                          bubble.modelData.author)
                            }
                            Text {
                                id: bubbleText
                                Layout.fillWidth: true
                                visible: bubble.modelData.plain.trim().length > 0
                                text: bubble.modelData.styled
                                textFormat: Text.StyledText
                                wrapMode: Text.Wrap
                                color: bubble.modelData.mine ? Theme.accentText : Theme.label
                                linkColor: bubble.modelData.mine ? Theme.accentText : Theme.accent
                                font.pointSize: Theme.body
                                onLinkActivated: (link) => session.activateLink(link, "url")
                            }
                            Text {
                                id: meta
                                textFormat: Text.PlainText
                                text: (bubble.modelData.mine ? "" : bubble.modelData.author + " · ")
                                      + bubble.modelData.time
                                color: bubble.modelData.mine ? Qt.alpha(palette.highlightedText, 0.8) : Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                            }
                        }
                        Accessible.role: Accessible.StaticText
                        Accessible.name: (bubble.modelData.mine ? qsTr("You") : bubble.modelData.author)
                                         + ": " + bubble.modelData.plain
                                         + (bubble.hasMedia ? " " + qsTr("%n attachment(s)", "", bubble.modelData.attachments.length) : "")
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.s3
                visible: root.chat.error.length > 0
                textFormat: Text.PlainText
                text: root.chat.error
                color: Theme.destructive
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.s2
                Layout.rightMargin: Theme.s2
                // Four files at once leave room for the messages.
                Layout.preferredHeight: Math.min(chatTray.implicitHeight, root.height / 3)
                visible: root.chat.attachments.count > 0
                enabled: !root.chat.sending
                contentWidth: availableWidth
                clip: true
                AttachmentTray {
                    id: chatTray
                    width: parent.width
                    attachments: root.chat.attachments
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Theme.s2
                ToolButton {
                    text: "+"
                    contentItem: Icon { name: "attach"; fallback: "+"; size: 16; color: Theme.secondaryLabel }
                    enabled: !root.chat.sending
                    onClicked: chatFiles.open()
                    Accessible.name: qsTr("Attach")
                    ToolTip.text: qsTr("Attach")
                    ToolTip.visible: hovered
                    ToolTip.delay: 800
                }
                TextArea {
                    id: messageField
                    Layout.fillWidth: true
                    verticalAlignment: TextEdit.AlignTop
                    placeholderText: qsTr("Message")
                    wrapMode: TextEdit.Wrap
                    // Each conversation has its own, and it stays until the
                    // server has taken the message.
                    text: root.chat.draft
                    onTextChanged: root.chat.draft = text
                    readOnly: root.chat.sending
                    Keys.onPressed: (event) => {
                        if (event.matches(StandardKey.Paste) && !root.chat.sending
                                && root.chat.attachments.pasteFromClipboard()) {
                            event.accepted = true
                        }
                    }
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & Qt.ShiftModifier) {
                            event.accepted = false
                        } else {
                            root.chat.sendDraft(); event.accepted = true
                        }
                    }
                    Accessible.name: qsTr("Message")
                }
                Button {
                    text: qsTr("Send")
                    highlighted: true
                    enabled: root.chat.canSend
                    onClicked: root.chat.sendDraft()
                }
            }
        }

        ListView {
            id: list
            visible: !root.chat.open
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
                visible: !root.unreadOnly || row.unread
                height: visible ? implicitHeight : 0

                width: list.width
                implicitHeight: layout.implicitHeight + Theme.s3 * 2
                color: hover.hovered ? Theme.surfaceRaised : "transparent"

                Accessible.role: Accessible.Button
                Accessible.name: row.participants + ", " + row.lastMessage

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                KeyboardPress {
                    id: press
                    onPressed: {
                        root.conversations.markRead(row.index)
                        root.chat.openConversation(row.participants, row.participantHandles,
                                                   row.lastStatusId)
                    }
                }
                TapHandler {
                    // G70 — the conversation opens as a chat.
                    onTapped: press.pressed()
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
                                textFormat: Text.PlainText
                                text: row.participants
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                font.bold: row.unread
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: row.timeAgo
                                color: Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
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

            ListState {
                anchors.centerIn: parent
                width: 280
                visible: list.count === 0
                loading: root.conversations.loading
                error: root.conversations.error
                empty: !session.signedIn ? qsTr("Sign in to see your direct messages.")
                                         : qsTr("No direct messages.")
                onRetry: root.conversations.refresh()
            }
        }
    }

    FileDialog {
        id: chatFiles
        title: qsTr("Attach")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Images and video (*.png *.jpg *.jpeg *.gif *.webp *.heic "
                           + "*.mp4 *.mov *.webm *.m4v)"),
                      qsTr("All files (*)")]
        onAccepted: {
            for (let i = 0; i < selectedFiles.length; ++i) {
                root.chat.attachments.attach(selectedFiles[i])
            }
        }
    }

    Component.onCompleted: root.conversations.refresh()

    // G70 — a new message: whom to, then the chat.
    Dialog {
        id: newMessage
        anchors.centerIn: parent
        width: Math.min(root.width - 24, 420)
        modal: true
        title: qsTr("New message")
        standardButtons: Dialog.Cancel | Dialog.Ok
        property var chosen: []
        function openDialog() {
            newMessage.chosen = []
            recipientField.clear()
            newMessage.open()
            recipientField.forceActiveFocus()
        }
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Write")
        onAccepted: if (newMessage.chosen.length > 0) {
            root.chat.startNew(newMessage.chosen.map((r) => r.handle).join(" "),
                               newMessage.chosen.map((r) => r.name).join(", "))
        }
        ColumnLayout {
            width: newMessage.availableWidth
            spacing: Theme.s2
            Flow {
                Layout.fillWidth: true
                spacing: Theme.s1
                Repeater {
                    model: newMessage.chosen
                    delegate: Button {
                        required property var modelData
                        required property int index
                        text: Theme.plain(modelData.name + "  ✕")
                        flat: true
                        onClicked: { const c = newMessage.chosen.slice(); c.splice(index, 1)
                                     newMessage.chosen = c }
                    }
                }
            }
            TextField {
                id: recipientField
                Layout.fillWidth: true
                placeholderText: qsTr("To…")
                onTextEdited: recipientTimer.restart()
                Timer { id: recipientTimer; interval: 250
                        onTriggered: root.chat.searchRecipients(recipientField.text) }
                Accessible.name: qsTr("Recipients")
            }
            Repeater {
                model: recipientField.text.length > 0 ? root.chat.recipientResults : []
                delegate: ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: Theme.plain(modelData.name + "  " + modelData.handle)
                    onClicked: { newMessage.chosen = newMessage.chosen.concat([modelData])
                                 recipientField.clear() }
                }
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Direct messages are not encrypted.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
    }
}
