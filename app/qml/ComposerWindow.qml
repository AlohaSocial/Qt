// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// 07 §1 — a separate window rather than a sheet, because a desktop composer
// is something people leave open while reading, drag files onto, and switch
// away from.
ApplicationWindow {
    id: win
    width: 620
    height: 560
    minimumWidth: 460
    minimumHeight: 380
    title: composer.replying ? qsTr("Reply") : qsTr("New post")
    color: Theme.background
    flags: Qt.Dialog

    function open() { visible = true; raise(); requestActivate(); editor.forceActiveFocus() }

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
                    text: qsTr("Replying to %1").arg(composer.replyToHandle)
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Text {
                    Layout.fillWidth: true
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
            placeholderText: qsTr("Content warning")
            text: composer.spoilerText
            onTextChanged: composer.spoilerText = text
            color: Theme.label
            background: Rectangle {
                radius: 6
                color: Theme.accentMuted
                border.color: Theme.separator
                border.width: 1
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
                    placeholderText: qsTr("What's happening?")
                    text: composer.body
                    onTextChanged: composer.body = text
                    wrapMode: TextEdit.Wrap
                    color: Theme.label
                    font.pointSize: Theme.body
                    selectByMouse: true
                    background: null
                    // Ctrl/⌘Return posts from anywhere in the composer.
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) {
                            composer.post()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }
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
            text: composer.error
            color: Theme.destructive
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        Text {
            id: attachmentProblem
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
                enabled: composer.attachments.count === 0 || composer.pollEnabled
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

            ComboBox {
                model: [qsTr("Public"), qsTr("Unlisted"), qsTr("Followers"),
                        qsTr("Direct message")]
                property var codes: ["public", "unlisted", "private", "direct"]
                currentIndex: codes.indexOf(composer.visibility)
                onActivated: (i) => composer.visibility = codes[i]
                implicitWidth: 150
                Accessible.name: qsTr("Who can see this")
            }

            // 07 §5 — the language a post is written in. It is what decides
            // whether a reader elsewhere is offered a translation, so it is
            // a visible control rather than a silent default.
            ComboBox {
                id: languageBox
                implicitWidth: 92
                editable: true
                model: ["en", "de", "fr", "es", "it", "nl", "pt", "pl", "sv",
                        "da", "fi", "cs", "ja", "zh", "ko", "ru", "ar"]
                Component.onCompleted: {
                    const i = model.indexOf(composer.language)
                    if (i >= 0) {
                        currentIndex = i
                    } else {
                        editText = composer.language
                    }
                }
                onActivated: composer.language = currentText
                onAccepted: composer.language = editText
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
                text: composer.remaining
                color: composer.overLimit ? Theme.destructive : Theme.secondaryLabel
                font.pointSize: Theme.footnote
                font.weight: composer.overLimit ? Font.Bold : Font.Normal
            }

            Button {
                text: composer.posting ? qsTr("Posting…")
                    : composer.scheduled ? qsTr("Schedule")
                                         : qsTr("Post")
                enabled: composer.canPost
                highlighted: true
                onClicked: composer.post()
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

        property date chosen: new Date(Date.now() + 60 * 60 * 1000)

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
            Text {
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

    Connections {
        target: composer
        function onPosted(id) { win.visible = false }
        function onScheduledPostCreated(id, when) { win.visible = false }
        function onAttachmentRejected(reason) { attachmentProblem.text = reason }
        function onBodyChanged() {
            // A successful attach clears whatever the last refusal said.
            if (composer.attachments.count > 0) {
                attachmentProblem.text = ""
            }
        }
    }
}
