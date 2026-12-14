// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// G19 — the people with a story right now, across the top of Photos: the
// reader's own first (with "+" to post one), a ring round those not yet
// watched. A click opens the player.
Rectangle {
    id: root
    readonly property var stories: session.stories
    signal playRequested(int personIndex)

    visible: root.stories.available
    implicitHeight: visible ? 92 : 0
    color: Theme.background

    ListView {
        id: rail
        anchors { fill: parent; leftMargin: Theme.s3; topMargin: Theme.s2 }
        orientation: ListView.Horizontal
        spacing: Theme.s3
        clip: true
        model: root.stories.rail
        header: Item {
            // G55 — one's own story.
            width: 68
            height: rail.height
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 52; height: 52; radius: 26
                color: Theme.controlFill
                Icon { anchors.centerIn: parent; name: "add"; fallback: "+"; size: 22; color: Theme.accent }
                TapHandler { onTapped: storyFile.open() }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Post a story")
            }
            Text {
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 }
                text: root.stories.posting ? qsTr("Posting…") : qsTr("Your story")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
            }
        }
        delegate: Item {
            id: person
            required property var modelData
            required property int index
            width: 68
            height: rail.height
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 56; height: 56; radius: 28
                color: "transparent"
                border.width: person.modelData.unseen ? 2 : 1
                border.color: person.modelData.unseen ? Theme.accent : Theme.separator
                Avatar {
                    anchors.centerIn: parent
                    size: 48
                    initials: person.modelData.initials
                    hue: person.modelData.hue
                    source: person.modelData.avatar
                }
            }
            Text {
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 }
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: person.modelData.own ? qsTr("You") : person.modelData.name
                color: Theme.label
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
            TapHandler { onTapped: root.playRequested(person.index) }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Stories from %1").arg(person.modelData.name)
        }
        Text {
            anchors { left: parent.left; leftMargin: 84; verticalCenter: parent.verticalCenter }
            visible: rail.count === 0 && !root.stories.loading
            text: qsTr("No stories right now")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.footnote
        }
    }
    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1; color: Theme.separator }

    FileDialog {
        id: storyFile
        title: qsTr("A picture or a video for your story")
        nameFilters: [qsTr("Images and video (*.png *.jpg *.jpeg *.gif *.webp *.heic *.mp4 *.mov *.webm)")]
        onAccepted: { storyDialog.file = selectedFile; storyDialog.open() }
    }
    Dialog {
        id: storyDialog
        property url file
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: 380
        modal: true
        title: qsTr("Your story")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Post for a day")
        onAccepted: root.stories.post(storyDialog.file, caption.text, duration.value)
        ColumnLayout {
            width: storyDialog.availableWidth
            spacing: Theme.s2
            TextArea { id: caption; Layout.fillWidth: true; placeholderText: qsTr("A caption (optional)")
                       verticalAlignment: TextEdit.AlignTop; wrapMode: TextEdit.Wrap }
            RowLayout {
                Text { text: qsTr("Shown for"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                SpinBox { id: duration; from: 3; to: 30; value: 7 }
                Text { text: qsTr("seconds"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("A story is gone after 24 hours. Videos can be up to 30 seconds.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
    }
}
