// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// G58 — Edit profile, the Apple app's sections in its words: the picture and
// banner, about you, the fields, who finds you, and what a new post starts
// with. Only what changed is sent. Where the server's identity backend owns
// the name and picture, that is said, and the rest is saved anyway.
Dialog {
    id: root

    /// session.profileEditor.
    property var editor: null

    modal: true
    title: qsTr("Edit profile")
    padding: 0
    closePolicy: Popup.CloseOnEscape

    /// Save was pressed: the dialog closes once the server has the changes.
    property bool closeWhenSaved: false
    onAboutToShow: root.closeWhenSaved = false
    onClosed: if (root.editor) root.editor.close()
    Connections {
        target: root.editor
        function onSaved() {
            if (root.closeWhenSaved && !root.editor.saving) root.close()
        }
    }

    component Section: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.topMargin: Theme.s3
        color: Theme.label
        font.pointSize: Theme.caption
        font.bold: true
        Accessible.role: Accessible.Heading
    }

    FileDialog {
        id: picker
        property bool forBanner: false
        title: picker.forBanner ? qsTr("Choose a banner") : qsTr("Choose a picture")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.gif *.webp *.heic)")]
        onAccepted: picker.forBanner ? root.editor.pickHeader(picker.selectedFile)
                                     : root.editor.pickAvatar(picker.selectedFile)
    }

    contentItem: ScrollView {
        implicitHeight: Math.min(form.implicitHeight + Theme.s4 * 2, 560)
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            id: form
            x: Theme.s4
            y: Theme.s3
            width: parent.width - Theme.s4 * 2
            spacing: Theme.s2
            enabled: root.editor !== null && !root.editor.loading

            Text {
                Layout.fillWidth: true
                visible: root.editor !== null && root.editor.loading
                text: qsTr("Loading…")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
            }

            // 05 §6 — never a failure: the server keeps these elsewhere.
            Rectangle {
                Layout.fillWidth: true
                visible: root.editor !== null && root.editor.managedByServer
                implicitHeight: managedText.implicitHeight + Theme.s2 * 2
                radius: Theme.radius
                color: Theme.surface
                Text {
                    id: managedText
                    anchors { fill: parent; margins: Theme.s2 }
                    text: qsTr("Your server manages your name and picture. Everything else "
                               + "was saved.")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
            }

            Section { text: qsTr("Pictures") }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: width / 3
                radius: Theme.radius
                clip: true
                color: Theme.accentMuted
                Image {
                    anchors.fill: parent
                    source: root.editor ? root.editor.headerUrl : ""
                    visible: source.toString().length > 0
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                Avatar {
                    anchors { left: parent.left; bottom: parent.bottom; margins: Theme.s2 }
                    initials: root.editor ? root.editor.avatarInitials : ""
                    hue: root.editor ? root.editor.avatarHue : 0
                    source: root.editor ? root.editor.avatarUrl : ""
                    size: 56
                    border.width: 2
                    border.color: Theme.background
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    text: qsTr("Picture")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Button {
                    flat: true
                    text: qsTr("Choose…")
                    onClicked: { picker.forBanner = false; picker.open() }
                }
                Button {
                    flat: true
                    visible: root.editor !== null && root.editor.avatarUrl.length > 0
                    text: qsTr("Remove")
                    onClicked: root.editor.removeAvatar()
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: qsTr("Banner")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Button {
                    flat: true
                    text: qsTr("Choose…")
                    onClicked: { picker.forBanner = true; picker.open() }
                }
                Button {
                    flat: true
                    visible: root.editor !== null && root.editor.headerUrl.length > 0
                    text: qsTr("Remove")
                    onClicked: root.editor.removeHeader()
                }
            }

            Section { text: qsTr("About you") }
            TextField {
                Layout.fillWidth: true
                placeholderText: qsTr("Display name")
                Accessible.name: qsTr("Display name")
                text: root.editor ? root.editor.displayName : ""
                enabled: root.editor !== null && !root.editor.managedByServer
                onTextEdited: root.editor.displayName = text
            }
            TextArea {
                verticalAlignment: TextEdit.AlignTop
                Layout.fillWidth: true
                Layout.preferredHeight: 88
                wrapMode: TextEdit.Wrap
                placeholderText: qsTr("Bio")
                Accessible.name: qsTr("Bio")
                background: Rectangle {
                    color: Theme.background
                    border.color: Theme.separator
                    border.width: 1
                    radius: 2
                }
                text: root.editor ? root.editor.note : ""
                onTextChanged: if (root.editor && text !== root.editor.note) root.editor.note = text
            }

            Section { text: qsTr("Fields") }
            Repeater {
                model: root.editor ? root.editor.fields : []
                delegate: RowLayout {
                    id: fieldRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    TextField {
                        id: fieldName
                        Layout.preferredWidth: 130
                        placeholderText: qsTr("Label")
                        Accessible.name: qsTr("Label")
                        text: fieldRow.modelData.name
                        onTextEdited: root.editor.setField(fieldRow.index, text, fieldValue.text)
                    }
                    TextField {
                        id: fieldValue
                        Layout.fillWidth: true
                        placeholderText: qsTr("Content")
                        Accessible.name: qsTr("Content")
                        text: fieldRow.modelData.value
                        onTextEdited: root.editor.setField(fieldRow.index, fieldName.text, text)
                    }
                    ToolButton {
                        text: "✕"
                        contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                        onClicked: root.editor.removeField(fieldRow.index)
                        Accessible.name: qsTr("Remove this field")
                    }
                }
            }
            Button {
                flat: true
                visible: root.editor !== null && root.editor.fields.length < root.editor.maxFields
                text: qsTr("Add a field")
                onClicked: root.editor.addField()
            }

            Section { text: qsTr("Who finds you") }
            CheckBox {
                text: qsTr("Approve who follows you")
                checked: root.editor !== null && root.editor.locked
                onToggled: root.editor.locked = checked
            }
            CheckBox {
                text: qsTr("Suggest this account to others")
                checked: root.editor !== null && root.editor.discoverable
                onToggled: root.editor.discoverable = checked
            }
            CheckBox {
                text: qsTr("Let search find your public posts")
                checked: root.editor !== null && root.editor.indexable
                onToggled: root.editor.indexable = checked
            }
            CheckBox {
                text: qsTr("This is an automated account")
                checked: root.editor !== null && root.editor.bot
                onToggled: root.editor.bot = checked
            }

            Section { text: qsTr("Posting defaults") }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    text: qsTr("Who sees new posts")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                ComboBox {
                    id: privacyBox
                    Layout.fillWidth: true
                    readonly property var keys: ["public", "unlisted", "private", "direct"]
                    model: [qsTr("Public"), qsTr("Unlisted"), qsTr("Followers"),
                            qsTr("Direct message")]
                    currentIndex: root.editor ? Math.max(0, privacyBox.keys.indexOf(root.editor.privacy)) : 0
                    onActivated: (index) => root.editor.privacy = privacyBox.keys[index]
                    Accessible.name: qsTr("Who sees new posts")
                }
            }
            CheckBox {
                text: qsTr("Mark my media sensitive by default")
                checked: root.editor !== null && root.editor.sensitive
                onToggled: root.editor.sensitive = checked
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("These are what a new post starts with. Every post can still be "
                           + "changed as you write it.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: Theme.s2
                visible: root.editor !== null && root.editor.error.length > 0
                textFormat: Text.PlainText
                text: root.editor ? root.editor.error : ""
                color: Theme.destructive
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            Item { implicitHeight: Theme.s2 }
        }
    }

    footer: DialogButtonBox {
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        Button {
            text: root.editor !== null && root.editor.saving ? qsTr("Saving…") : qsTr("Save")
            enabled: root.editor !== null && root.editor.hasChanges && !root.editor.saving
            // Not the accept role: the dialog stays open until the server
            // has the changes, and says so when it refuses.
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: { root.closeWhenSaved = true; root.editor.save() }
        }
    }
}
