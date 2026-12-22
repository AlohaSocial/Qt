// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Who watched one of the reader's own stories, or what they said to it.
Dialog {
    id: root
    required property var answers
    property bool reactions: false
    property string storyId: ""
    signal personRequested(string accountId)

    function show(storyId: string, reactions: bool) {
        root.storyId = storyId
        root.reactions = reactions
        root.load()
        root.open()
    }
    function load() {
        if (root.reactions) root.answers.loadAnswers(root.storyId)
        else root.answers.loadViewers(root.storyId)
    }

    modal: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(380, parent ? parent.width - 40 : 380)
    height: Math.min(440, parent ? parent.height - 40 : 440)
    title: root.reactions ? qsTr("Reactions") : qsTr("Seen by")
    standardButtons: Dialog.Close

    contentItem: Item {
        BusyIndicator {
            anchors.centerIn: parent
            running: root.answers.loading
            visible: running
        }
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width
            visible: !root.answers.loading && list.count === 0
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: root.answers.error.length > 0 ? root.answers.error
                    : root.reactions ? qsTr("No reactions yet.") : qsTr("Nobody has watched this yet.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
            }
            Button {
                Layout.alignment: Qt.AlignHCenter
                visible: root.answers.error.length > 0
                flat: true
                text: qsTr("Try again")
                onClicked: root.load()
            }
        }
        ListView {
            id: list
            anchors.fill: parent
            clip: true
            model: root.answers.people
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                onClicked: root.personRequested(row.modelData.accountId)
                Accessible.name: row.modelData.name
                                 + (row.modelData.emoji ? " " + qsTr("Reacted %1").arg(row.modelData.emoji) : "")
                                 + (row.modelData.text ? " " + row.modelData.text : "")
                contentItem: RowLayout {
                    spacing: Theme.s3
                    Avatar {
                        Layout.alignment: Qt.AlignTop
                        initials: row.modelData.initials
                        hue: row.modelData.hue
                        source: row.modelData.avatar
                        size: 32
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            textFormat: Text.PlainText
                            text: row.modelData.name
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            textFormat: Text.PlainText
                            text: row.modelData.text || row.modelData.handle
                            color: row.modelData.text ? Theme.label : Theme.secondaryLabel
                            font.pointSize: row.modelData.text ? Theme.footnote : Theme.caption
                            wrapMode: row.modelData.text ? Text.Wrap : Text.NoWrap
                            elide: row.modelData.text ? Text.ElideNone : Text.ElideRight
                        }
                    }
                    Text {
                        visible: text.length > 0
                        textFormat: Text.PlainText
                        text: row.modelData.emoji
                        font.pointSize: Theme.title3
                    }
                    Text {
                        visible: root.reactions && !isNaN(row.modelData.when)
                        textFormat: Text.PlainText
                        text: row.modelData.when.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                }
            }
        }
    }
}
