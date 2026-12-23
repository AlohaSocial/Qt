// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// 07 §1 — a separate window rather than a sheet, because a desktop composer
// is something people leave open while reading, drag files onto, and switch
// away from.
ApplicationWindow {
    id: win
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    width: 760
    height: 580
    minimumWidth: 600
    minimumHeight: 380
    title: composer.mode === "edit" ? qsTr("Edit post")
         : composer.replying ? qsTr("Reply") : qsTr("New post")
    color: Theme.background
    flags: Qt.Dialog

    function open() { composer.loadTeams(); visible = true; raise(); requestActivate(); editor.forceActiveFocus()
                      // Writing goes on after the names of a reply, or the text of an edit.
                      editor.cursorPosition = editor.length }

    // G54 — the last questions before a post goes: descriptions missing
    // (when Settings asks for that), or "Post this?" for those who want it.
    function requestPost() {
        if (!composer.canPost) {
            return
        }
        if (settings.warnMissingDescriptions && composer.missingAltText > 0) {
            altConfirm.open()
        } else if (settings.askBeforePosting) {
            postConfirm.open()
        } else {
            composer.post()
        }
    }

    // G47 — closing with something written asks what to keep. An edit of a
    // published post is not a draft: closing it leaves the post as it was.
    property bool closingConfirmed: false
    onClosing: (close) => {
        if (win.closingConfirmed || !composer.hasContent || composer.posting) {
            win.closingConfirmed = false
            composer.leave()
            return
        }
        close.accepted = false
        closeConfirm.open()
    }

    // G46 — the word being typed at the caret, if it is one that has
    // suggestions: "@ali", "#foto", ":blob".
    function wordAtCaret(field) {
        const before = field.text.substring(0, field.cursorPosition)
        const match = before.match(/(^|\s)([@#:][\w.@-]*)$/)
        return match ? match[2] : ""
    }

    // 07 §4 — dragging a file onto the composer is the desktop's own gesture
    // and is the reason this is a window rather than a sheet.
    DropArea {
        anchors.fill: parent
        onDropped: (drop) => {
            if (!composer.canAttach) {
                return
            }
            for (let i = 0; i < drop.urls.length; ++i) {
                composer.attachments.attach(drop.urls[i])
            }
            drop.accept()
        }

        Rectangle {
            anchors.fill: parent
            visible: parent.containsDrag
            color: Theme.accentMuted
            opacity: 0.85
            z: 50
            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: composer.canAttach ? qsTr("Drop to attach")
                                         : qsTr("No room for another attachment")
                color: Theme.label
                font.pointSize: Theme.title3
            }
        }
    }

    ColumnLayout {
        anchors { fill: parent; margins: Theme.s4 }
        spacing: Theme.s3

        // What is being written stays with its account when another is shown.
        ComposerAuthor {
            Layout.maximumWidth: parent.width
            onFailed: (reason) => attachmentProblem.text = reason
        }

        // Reply context, collapsible — 07 §1.
        Rectangle {
            Layout.fillWidth: true
            visible: composer.replying
            implicitHeight: replyRow.implicitHeight + Theme.s2 * 2
            radius: Theme.radius
            color: Theme.surfaceRaised
            ColumnLayout {
                id: replyRow
                anchors { fill: parent; margins: Theme.s2 }
                spacing: 2
                Text {
                    text: composer.replyToHandle.length > 0
                          ? qsTr("Replying to %1").arg(composer.replyToHandle)
                          : qsTr("Continuing your thread")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: composer.replyToExcerpt
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.Wrap
                }
            }
        }

        // Content warning field, shown when enabled.
        TextField {
            Layout.fillWidth: true
            visible: composer.contentWarning
            Accessible.name: placeholderText
            placeholderText: qsTr("Content warning")
            text: composer.spoilerText
            onTextChanged: composer.spoilerText = text
        }
        // G51 — the warnings people reach for most, one click each.
        Flow {
            Layout.fillWidth: true
            visible: composer.contentWarning
            spacing: Theme.s1
            Repeater {
                model: [qsTr("Spoiler"), qsTr("Food"), qsTr("Politics"), qsTr("Mental health"),
                        qsTr("Eye contact"), qsTr("Work")]
                delegate: Button {
                    required property string modelData
                    text: modelData
                    flat: true
                    font.pointSize: Theme.caption
                    onClicked: composer.spoilerText = modelData
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 100
            radius: Theme.radius
            color: Theme.surface
            border.color: editor.activeFocus ? Theme.accent : Theme.separator
            border.width: 1

            ScrollView {
                anchors { fill: parent; margins: Theme.s2 }
                TextArea {
                    id: editor
                    Accessible.name: placeholderText
                    placeholderText: qsTr("What's happening?")
                    verticalAlignment: TextEdit.AlignTop
                    text: composer.body
                    onTextChanged: composer.body = text
                    wrapMode: TextEdit.Wrap
                    color: Theme.label
                    font.pointSize: Theme.body
                    selectByMouse: true
                    background: null
                    onCursorPositionChanged: completionTimer.restart()
                    // G52 — an image on the clipboard becomes an attachment;
                    // text pastes as text.
                    Keys.onPressed: (event) => {
                        if (event.matches(StandardKey.Paste) && composer.pasteFromClipboard()) {
                            event.accepted = true
                            return
                        }
                        // G46 — the suggestion list takes the arrows, Return
                        // and Tab while it is open.
                        if (suggestions.visible) {
                            if (event.key === Qt.Key_Down) {
                                suggestionList.incrementCurrentIndex(); event.accepted = true
                            } else if (event.key === Qt.Key_Up) {
                                suggestionList.decrementCurrentIndex(); event.accepted = true
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                                       || event.key === Qt.Key_Tab) {
                                suggestions.choose(suggestionList.currentIndex); event.accepted = true
                            } else if (event.key === Qt.Key_Escape) {
                                composer.clearCompletions(); event.accepted = true
                            }
                        }
                    }
                    // Ctrl/⌘Return posts from anywhere in the composer.
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) {
                            win.requestPost()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }
                }
            }
        }

        // G49 — the thread's further parts, each answering the one before.
        Repeater {
            model: composer.threadParts
            delegate: RowLayout {
                id: part
                required property int index
                required property string modelData
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    textFormat: Text.PlainText
                    Layout.alignment: Qt.AlignTop
                    text: (composer.threadPosted + part.index + 2) + "/"
                          + (composer.threadPosted + composer.threadParts.length + 1)
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
                TextArea {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 60
                    text: part.modelData
                    wrapMode: TextEdit.Wrap
                    placeholderText: qsTr("Continue the thread…")
                    verticalAlignment: TextEdit.AlignTop
                    onTextChanged: composer.setThreadPart(part.index, text)
                    Accessible.name: qsTr("Part %1 of the thread").arg(part.index + 2)
                }
                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    text: "✕"
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                    Accessible.name: qsTr("Remove this part")
                    onClicked: composer.removeThreadPart(part.index)
                }
            }
        }
        CheckBox {
            visible: composer.threadParts.length > 0
            text: qsTr("Number the parts (1/%1)")
                  .arg(composer.threadPosted + composer.threadParts.length + 1)
            checked: composer.numberThread
            onToggled: composer.numberThread = checked
        }

        // G54 — the post as it will read.
        Rectangle {
            Layout.fillWidth: true
            visible: previewButton.checked
            implicitHeight: previewColumn.implicitHeight + Theme.s3 * 2
            radius: Theme.radius
            color: Theme.surfaceRaised
            ColumnLayout {
                id: previewColumn
                anchors { fill: parent; margins: Theme.s3 }
                spacing: Theme.s1
                Text {
                    text: composer.author.name || qsTr("You")
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.bold: true
                    font.pointSize: Theme.footnote
                }
                Text {
                    Layout.fillWidth: true
                    visible: composer.contentWarning && composer.spoilerText.length > 0
                    textFormat: Text.PlainText
                    text: qsTr("Content warning: %1").arg(composer.spoilerText)
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.StyledText
                    // Mentions, hashtags and links in the accent, as a row draws them.
                    text: composer.body.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                          .replace(/(^|\s)([@#][\w.@-]+|https?:\/\/\S+)/g,
                                   "$1<font color=\"" + Theme.accent + "\">$2</font>")
                          .replace(/\n/g, "<br>")
                    color: Theme.label
                    font.pointSize: Theme.body
                    wrapMode: Text.Wrap
                }
                Text {
                    visible: composer.attachments.count > 0 || composer.pollEnabled
                    textFormat: Text.PlainText
                    text: composer.pollEnabled ? qsTr("With a poll")
                                               : qsTr("With %n attachment(s)", "", composer.attachments.count)
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
            }
        }

        // G35 — the post this one quotes.
        Rectangle {
            Layout.fillWidth: true
            visible: composer.quoting.statusId !== undefined
            implicitHeight: quoteColumn.implicitHeight + Theme.s2 * 2
            radius: Theme.radius
            color: Theme.surfaceRaised
            border.width: 1
            border.color: Theme.separator
            RowLayout {
                anchors { fill: parent; margins: Theme.s2 }
                ColumnLayout {
                    id: quoteColumn
                    Layout.fillWidth: true
                    spacing: 2
                    Text { textFormat: Text.PlainText; text: qsTr("Quoting %1").arg(composer.quoting.authorName || "")
                           color: Theme.secondaryLabel; font.pointSize: Theme.caption }
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: composer.quoting.excerpt || ""
                           color: Theme.label; font.pointSize: Theme.footnote
                           wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight }
                }
                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    text: "✕"
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.label }
                    Accessible.name: qsTr("Don't quote")
                    onClicked: composer.clearQuote()
                }
            }
        }

        // -- The attachment tray. 07 §4. -------------------------------------
        AttachmentTray {
            Layout.fillWidth: true
            visible: composer.attachments.count > 0
        }

        // 07 §4 / 10 §6 — this app cannot write alt text, so the one thing it
        // can do is make sure the field is not forgotten. On by default and
        // not dismissible.
        Rectangle {
            Layout.fillWidth: true
            visible: composer.missingAltText > 0
            implicitHeight: altWarning.implicitHeight + Theme.s2 * 2
            radius: 6
            color: Theme.accentMuted
            RowLayout {
                anchors { fill: parent; margins: Theme.s2 }
                spacing: Theme.s2
                Icon {
                    name: "warning"
                    fallback: "⚠"
                    color: Theme.accent
                    size: 14
                }
                Text {
                    id: altWarning
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: qsTr("%n attachment(s) have no description. Anyone "
                               + "using a screen reader will not know what "
                               + "they show.", "", composer.missingAltText)
                    color: Theme.label
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
            }
        }

        // -- The poll editor. 07 §3. -----------------------------------------
        PollEditor {
            Layout.fillWidth: true
            visible: composer.pollEnabled
        }

        // A hint under the box says which games a post has to play. It never
        // shows a number, because the roll happens once, at posting — 07 §2.
        Text {
            Layout.fillWidth: true
            visible: composer.pendingGames.length > 0
            textFormat: Text.PlainText
            text: qsTr("This post will play: %1").arg(composer.pendingGames.join(", "))
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
        }

        // 07 §7 — a scheduled post does not appear in any timeline, so the
        // row says where it is going and offers the way back.
        RowLayout {
            Layout.fillWidth: true
            visible: composer.scheduled
            spacing: Theme.s2
            Icon {
                name: "clock"
                fallback: "⏱"
                color: Theme.accent
                size: 14
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: composer.scheduleProblem.length > 0
                      ? composer.scheduleProblem
                      : qsTr("Scheduled for %1. It won't appear until then.")
                        .arg(Qt.formatDateTime(composer.scheduledAt, Locale.ShortFormat))
                color: composer.scheduleProblem.length > 0 ? Theme.destructive
                                                           : Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            ToolButton {
                text: "✕"
                contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                onClicked: composer.clearSchedule()
                Accessible.name: qsTr("Post immediately instead")
            }
        }

        Text {
            Layout.fillWidth: true
            visible: composer.error.length > 0
            textFormat: Text.PlainText
            text: composer.error
            color: Theme.destructive
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        Text {
            id: attachmentProblem
            textFormat: Text.PlainText
            Layout.fillWidth: true
            visible: text.length > 0
            color: Theme.destructive
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2

            ToolButton {
                text: "\u{1F5BC}"
                contentItem: Icon { name: "image"; fallback: "▣"; size: 16; color: Theme.label }
                enabled: composer.canAttach
                onClicked: filePicker.open()
                ToolTip.text: composer.pollEnabled
                              ? qsTr("A post can have a poll or media, not both")
                              : qsTr("Attach a photo or video")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Attach media")
            }

            ToolButton {
                text: "\u{1F4CA}"
                contentItem: Icon { name: "poll"; fallback: "☰"; size: 16; color: Theme.label }
                checked: composer.pollEnabled
                enabled: (composer.attachments.count === 0 || composer.pollEnabled) && !composer.pollLocked
                onClicked: composer.pollEnabled = !composer.pollEnabled
                ToolTip.text: qsTr("Add a poll")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Add a poll")
            }

            ToolButton {
                text: "⚠"
                contentItem: Icon { name: "warning"; fallback: "⚠"; size: 16; color: Theme.label }
                checked: composer.contentWarning
                onClicked: composer.contentWarning = !composer.contentWarning
                ToolTip.text: qsTr("Content warning")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Content warning")
            }

            ToolButton {
                text: "⏱"
                contentItem: Icon { name: "clock"; fallback: "⏱"; size: 16; color: Theme.label }
                checked: composer.scheduled
                onClicked: scheduleDialog.open()
                ToolTip.text: qsTr("Schedule this post")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Schedule")
            }

            ToolButton {
                text: ":)"
                contentItem: Icon { name: "emoji"; fallback: "☺"; size: 16; color: Theme.label }
                onClicked: { composer.loadCustomEmojis(); emojiPicker.open() }
                ToolTip.text: qsTr("Add an emoji")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Add an emoji")
            }

            ToolButton {
                text: qsTr("Sensitive")
                visible: composer.attachments.count > 0
                contentItem: Icon { name: "eye-off"; fallback: "○"; size: 16; color: Theme.label }
                checked: composer.sensitive
                onClicked: composer.sensitive = !composer.sensitive
                ToolTip.text: qsTr("Mark media as sensitive")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Mark media as sensitive")
            }

            ToolButton {
                text: qsTr("More")
                contentItem: Icon { name: "more"; fallback: "⋯"; size: 16; color: Theme.label }
                onClicked: moreMenu.popup()
                Accessible.name: qsTr("More options")
                Menu {
                    id: moreMenu
                    MenuItem {
                        text: qsTr("Add to thread")
                        enabled: composer.mode !== "edit" && !composer.scheduled
                        onTriggered: composer.addThreadPart()
                    }
                    MenuItem {
                        text: qsTr("Post it as a card…")
                        enabled: composer.canAttach && composer.body.trim().length > 0
                        onTriggered: cardDialog.open()
                    }
                    // G53, G56 — Nextcloud Social and the Nextcloud underneath.
                    // They read the shown account's Nextcloud, so not for a
                    // post that belongs to another account.
                    readonly property bool nextcloudTools: composer.author.nextcloud && composer.authorIsShown
                    // Nextcloud Social's own rule; elsewhere it would mislead.
                    onAboutToShow: {
                        for (let i = 0; i < moreMenu.count; ++i) {
                            const item = moreMenu.itemAt(i)
                            if (item.subMenu === replyMenu) {
                                item.visible = composer.author.nextcloud
                                item.height = item.visible ? item.implicitHeight : 0
                            }
                        }
                    }
                    MenuSeparator { visible: composer.author.nextcloud; height: visible ? implicitHeight : 0 }
                    // G97 — the Nextcloud Assistant, when switched on and offered.
                    MenuItem {
                        visible: ["core:text2text:proofread", "core:text2text:reformulation",
                                  "core:text2text:simplification", "core:text2text:changetone"]
                                 .some(t => session.nextcloud.assistantCan(t))
                        height: visible ? implicitHeight : 0
                        text: qsTr("Rewrite…")
                        enabled: composer.body.trim().length > 0
                        onTriggered: rewriteSheet.openWith(composer.body)
                    }
                    MenuItem {
                        visible: session.nextcloudLoginAvailable && composer.authorIsShown
                        height: visible ? implicitHeight : 0
                        text: qsTr("Attach from your Nextcloud…")
                        enabled: composer.canAttach
                        onTriggered: ncSheets.openFiles()
                    }
                    MenuItem {
                        visible: moreMenu.nextcloudTools
                        height: visible ? implicitHeight : 0
                        text: qsTr("Add a GIF…")
                        enabled: composer.canAttach
                        onTriggered: ncSheets.openGifs()
                    }
                    MenuItem {
                        visible: moreMenu.nextcloudTools && composer.mode !== "edit"
                        height: visible ? implicitHeight : 0
                        text: composer.place.name ? qsTr("Place: %1").arg(Theme.plain(composer.place.name)) : qsTr("Add a place…")
                        onTriggered: composer.place.name ? (composer.place = {}) : ncSheets.openPlaces()
                    }
                    MenuItem {
                        visible: composer.author.nextcloud
                        height: visible ? implicitHeight : 0
                        text: qsTr("Made with AI")
                        checkable: true
                        checked: composer.aiGenerated
                        onTriggered: composer.aiGenerated = checked
                    }
                    Menu {
                        id: replyMenu
                        title: qsTr("Who can reply")
                        enabled: composer.mode !== "edit"
                        Repeater {
                            model: [{ key: "", label: qsTr("Anyone") },
                                    { key: "followers", label: qsTr("Your followers") },
                                    { key: "following", label: qsTr("People you follow") },
                                    { key: "mentioned", label: qsTr("Only people mentioned") },
                                    { key: "nobody", label: qsTr("No one") }]
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.label
                                checkable: true
                                checked: composer.replyPolicy === modelData.key
                                onTriggered: composer.replyPolicy = modelData.key
                            }
                        }
                    }
                    // G35 — who may quote this post.
                    Menu {
                        title: qsTr("Who can quote")
                        Repeater {
                            model: [{ key: "public", label: qsTr("Anyone") },
                                    { key: "followers", label: qsTr("Your followers") },
                                    { key: "nobody", label: qsTr("Only you") }]
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.label
                                checkable: true
                                checked: composer.quotePolicy === modelData.key
                                onTriggered: composer.quotePolicy = modelData.key
                            }
                        }
                    }
                    MenuSeparator {}
                    MenuItem {
                        text: qsTr("Drafts…")
                        onTriggered: draftsDialog.open()
                    }
                    MenuItem {
                        text: qsTr("Discard")
                        enabled: composer.hasContent
                        onTriggered: { composer.discard(); win.closingConfirmed = true; win.close() }
                    }
                }
            }

            ToolButton {
                id: previewButton
                text: qsTr("Preview")
                checkable: true
                contentItem: Icon { name: "eye"; fallback: "◉"; size: 16; color: Theme.label }
                ToolTip.text: qsTr("Preview")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Preview")
            }

            ComboBox {
                // An edit cannot change who sees the post.
                enabled: composer.mode !== "edit"
                model: [qsTr("Public"), qsTr("Unlisted"), qsTr("Followers"),
                        qsTr("Direct message")]
                property var codes: ["public", "unlisted", "private", "direct"]
                currentIndex: codes.indexOf(composer.visibility)
                onActivated: (i) => composer.visibility = codes[i]
                implicitWidth: 132
                Accessible.name: qsTr("Who can see this")
            }

            // 07 §5 — the language a post is written in. It is what decides
            // whether a reader elsewhere is offered a translation, so it is
            // a visible control rather than a silent default.
            ComboBox {
                id: languageBox
                implicitWidth: 84
                // G51 — every language, by name; typing a name jumps to it.
                model: composer.languages
                textRole: "name"
                valueRole: "code"
                displayText: composer.language.toUpperCase()
                currentIndex: indexOfValue(composer.language)
                onActivated: composer.language = currentValue
                ToolTip.text: qsTr("The language this post is written in")
                ToolTip.visible: hovered
                Accessible.name: qsTr("Post language")
            }

            Text {
                visible: composer.visibilityClamped
                text: qsTr("matches the post you're replying to")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
                Layout.maximumWidth: 150
            }

            Item { Layout.fillWidth: true }

            Text {
                textFormat: Text.PlainText
                text: composer.remaining
                color: composer.overLimit ? Theme.destructive : Theme.secondaryLabel
                font.pointSize: Theme.footnote
                font.weight: composer.overLimit ? Font.Bold : Font.Normal
            }

            Button {
                text: composer.posting ? qsTr("Posting…")
                    : composer.mode === "edit" ? qsTr("Save")
                    : composer.scheduled ? qsTr("Schedule")
                    : composer.threadParts.length > 0 ? qsTr("Post thread")
                                                      : qsTr("Post")
                enabled: composer.canPost
                highlighted: true
                onClicked: win.requestPost()
                // The reason it is disabled, rather than a dead button with
                // no explanation.
                ToolTip.text: composer.blockedReason
                ToolTip.visible: hovered && !composer.canPost
                                 && composer.blockedReason.length > 0
            }
        }
    }

    FileDialog {
        id: filePicker
        title: qsTr("Attach")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Images and video (*.png *.jpg *.jpeg *.gif *.webp *.heic "
                           + "*.mp4 *.mov *.webm *.m4v)"),
                      qsTr("All files (*)")]
        onAccepted: {
            for (let i = 0; i < selectedFiles.length; ++i) {
                composer.attachments.attach(selectedFiles[i])
            }
        }
    }

    Dialog {
        id: scheduleDialog
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Schedule this post")
        standardButtons: Dialog.Cancel | Dialog.Ok

        property alias chosen: schedulePicker.value

        onAccepted: composer.scheduledAt = scheduleDialog.chosen

        ColumnLayout {
            spacing: Theme.s3
            Text {
                text: qsTr("When should this go out?")
                color: Theme.label
                font.pointSize: Theme.footnote
            }
            RowLayout {
                spacing: Theme.s2
                Repeater {
                    model: [
                        { label: qsTr("In an hour"), ms: 3600000 },
                        { label: qsTr("Tomorrow morning"), ms: -1 },
                        { label: qsTr("In a week"), ms: 604800000 }
                    ]
                    delegate: Button {
                        required property var modelData
                        text: modelData.label
                        onClicked: {
                            if (modelData.ms > 0) {
                                scheduleDialog.chosen =
                                    new Date(Date.now() + modelData.ms)
                            } else {
                                // 09:00 local, tomorrow.
                                let d = new Date()
                                d.setDate(d.getDate() + 1)
                                d.setHours(9, 0, 0, 0)
                                scheduleDialog.chosen = d
                            }
                        }
                    }
                }
            }
            DateTimePicker { id: schedulePicker }
            Text {
                textFormat: Text.PlainText
                text: Qt.formatDateTime(scheduleDialog.chosen, Locale.LongFormat)
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
            }
            Text {
                // 07 §7 — the server's own floor, stated before the post is
                // written rather than after it is refused.
                text: qsTr("Has to be at least five minutes from now.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
        }
    }

    // G46 — suggestions for the word at the caret, a moment after typing
    // stops, in a list under the caret.
    Timer {
        id: completionTimer
        interval: 220
        onTriggered: {
            const word = win.wordAtCaret(editor)
            if (word.length > 1) {
                composer.complete(word)
            } else {
                composer.clearCompletions()
            }
        }
    }
    Popup {
        id: suggestions
        parent: editor
        visible: composer.completions.length > 0 && editor.activeFocus
        x: Math.min(editor.cursorRectangle.x, editor.width - width)
        y: editor.cursorRectangle.y + editor.cursorRectangle.height + 4
        width: 280
        padding: 4
        closePolicy: Popup.NoAutoClose
        function choose(i) {
            const item = composer.completions[i]
            if (!item) {
                return
            }
            const caret = composer.applyCompletion(composer.completionToken, item.insert,
                                                   editor.cursorPosition)
            editor.cursorPosition = caret
        }
        contentItem: ListView {
            id: suggestionList
            implicitHeight: contentHeight
            model: composer.completions
            currentIndex: 0
            interactive: false
            delegate: ItemDelegate {
                id: suggestion
                required property var modelData
                required property int index
                width: ListView.view.width
                highlighted: ListView.isCurrentItem
                onClicked: suggestions.choose(suggestion.index)
                contentItem: RowLayout {
                    spacing: Theme.s2
                    Image {
                        visible: suggestion.modelData.image.length > 0
                        source: suggestion.modelData.image
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: suggestion.modelData.label
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                        Layout.maximumWidth: 150
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: suggestion.modelData.detail
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }

    // G46 — the server's own emoji, then the common ones.
    Popup {
        id: emojiPicker
        anchors.centerIn: Overlay.overlay
        width: 340
        height: 300
        modal: true
        readonly property var common: ["😀", "😂", "🙂", "😉", "😍", "🥰", "😎", "🤔", "😅", "😭",
                                       "😡", "👍", "👎", "👏", "🙏", "💪", "🎉", "❤️", "🔥", "✨",
                                       "🌺", "🌊", "☀️", "🌧️", "🐈", "🐕", "☕", "🍕", "📷", "🎵"]
        function insert(text) {
            const at = editor.cursorPosition
            composer.body = composer.body.substring(0, at) + text + composer.body.substring(at)
            editor.cursorPosition = at + text.length
            emojiPicker.close()
            editor.forceActiveFocus()
        }
        contentItem: ScrollView {
            clip: true
            ColumnLayout {
                width: emojiPicker.availableWidth
                spacing: Theme.s2
                Text {
                    visible: composer.customEmojis.length > 0
                    text: qsTr("From your server")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 2
                    Repeater {
                        model: composer.customEmojis
                        delegate: ToolButton {
                            required property var modelData
                            implicitWidth: 34
                            implicitHeight: 34
                            contentItem: Image { source: modelData.url; fillMode: Image.PreserveAspectFit
                                                 sourceSize: Qt.size(48, 48); asynchronous: true }
                            Accessible.name: ":" + modelData.shortcode + ":"
                            ToolTip.text: Accessible.name
                            ToolTip.visible: hovered
                            onClicked: emojiPicker.insert(":" + modelData.shortcode + ": ")
                        }
                    }
                }
                Text {
                    text: qsTr("Emoji")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 2
                    Repeater {
                        model: emojiPicker.common
                        delegate: ToolButton {
                            required property string modelData
                            implicitWidth: 34
                            implicitHeight: 34
                            text: modelData
                            font.pointSize: Theme.title3
                            onClicked: emojiPicker.insert(modelData)
                        }
                    }
                }
            }
        }
    }

    // G51 — the text as an image on a coloured ground, attached with the
    // text as its description, as Apple's "Post it as a card".
    Dialog {
        id: cardDialog
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Post it as a card")
        standardButtons: Dialog.Cancel | Dialog.Ok
        property int choice: 0
        readonly property var grounds: [
            { name: qsTr("Sunset"), from: "#ff7e5f", to: "#feb47b", ink: "#ffffff" },
            { name: qsTr("Ocean"), from: "#2193b0", to: "#6dd5ed", ink: "#ffffff" },
            { name: qsTr("Forest"), from: "#134e5e", to: "#71b280", ink: "#ffffff" },
            { name: qsTr("Paper"), from: "#fbf4ea", to: "#f1e4d0", ink: "#241d19" },
            { name: qsTr("Night"), from: "#232526", to: "#414345", ink: "#ffffff" }]
        onAccepted: card.grabToImage((result) => {
            const url = composer.temporaryImageUrl()
            if (result.saveToFile(url)) {
                composer.attachments.attach(url, composer.body)
            } else {
                attachmentProblem.text = qsTr("The card couldn't be made.")
            }
        }, Qt.size(1080, 1080))
        ColumnLayout {
            spacing: Theme.s3
            Rectangle {
                id: card
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 260
                implicitHeight: 260
                gradient: Gradient {
                    GradientStop { position: 0; color: cardDialog.grounds[cardDialog.choice].from }
                    GradientStop { position: 1; color: cardDialog.grounds[cardDialog.choice].to }
                }
                Text {
                    anchors { fill: parent; margins: 22 }
                    textFormat: Text.PlainText
                    text: composer.body
                    color: cardDialog.grounds[cardDialog.choice].ink
                    font.pointSize: Math.max(11, 22 - composer.body.length / 20)
                    font.bold: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
            }
            RowLayout {
                spacing: Theme.s1
                Repeater {
                    model: cardDialog.grounds
                    delegate: Button {
                        required property var modelData
                        required property int index
                        text: modelData.name
                        checkable: true
                        checked: cardDialog.choice === index
                        onClicked: cardDialog.choice = index
                    }
                }
            }
        }
    }

    Dialog {
        id: draftsDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(win.width - 40, 520)
        height: Math.min(win.height - 40, 440)
        modal: true
        title: qsTr("Drafts")
        standardButtons: Dialog.Close
        contentItem: DraftsList { onOpened: draftsDialog.close() }
    }

    Dialog {
        id: altConfirm
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Some media has no description")
        Text {
            width: 320
            text: qsTr("Anyone using a screen reader will not know what it shows.")
            color: Theme.label
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Add a description"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Post anyway"); highlighted: true
                     DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: settings.askBeforePosting ? postConfirm.open() : composer.post()
    }

    Dialog {
        id: postConfirm
        anchors.centerIn: Overlay.overlay
        modal: true
        title: composer.mode === "edit" ? qsTr("Save the changes?") : qsTr("Post this?")
        footer: DialogButtonBox {
            Button { text: qsTr("Keep writing"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: composer.mode === "edit" ? qsTr("Save") : qsTr("Post"); highlighted: true
                     DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: composer.post()
    }

    Dialog {
        id: closeConfirm
        anchors.centerIn: Overlay.overlay
        modal: true
        title: composer.mode === "edit" ? qsTr("Discard your changes?")
                                        : qsTr("Keep this post as a draft?")
        footer: DialogButtonBox {
            Button {
                text: composer.mode === "edit" ? qsTr("Keep editing") : qsTr("Keep writing")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: qsTr("Discard")
                DialogButtonBox.buttonRole: DialogButtonBox.DestructiveRole
                onClicked: { composer.discard(); closeConfirm.close()
                             win.closingConfirmed = true; win.close() }
            }
            Button {
                visible: composer.mode !== "edit"
                text: qsTr("Save draft")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        onAccepted: { composer.saveDraft(); composer.reset(); win.closingConfirmed = true; win.close() }
    }

    ComposerNextcloud { id: ncSheets }

    Connections {
        target: composer
        function onOpenRequested() { win.open() }
        function onPosted(id) { win.visible = false }
        // A post that failed after its window was closed comes back.
        function onPostingChanged() { if (composer.error.length > 0 && !win.visible) win.open() }
        function onHeld(message) { win.visible = false }
        function onQueued() { win.visible = false }
        function onScheduledPostCreated(id, when) { win.visible = false }
        function onAttachmentRejected(reason) { attachmentProblem.text = reason }
        function onBodyChanged() {
            // A successful attach clears whatever the last refusal said.
            if (composer.attachments.count > 0) {
                attachmentProblem.text = ""
            }
        }
    }

    RewriteSheet {
        id: rewriteSheet
        onAccepted: (text) => composer.body = text
    }
}
