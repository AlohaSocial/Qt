// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G37 — every version of an edited post, oldest first, in the web app's
// words: "As first posted", then each "Edited" with its time. Each later
// version shows what changed since the one before: added words in bold,
// removed words struck through.
Dialog {
    id: root

    required property var app
    readonly property var history: root.app.editHistory

    modal: true
    title: qsTr("Edit history")
    standardButtons: Dialog.Close

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.s2

        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: root.history.loading
            running: visible
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: root.history.error.length > 0
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.history.error
                color: Theme.destructive
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            Button {
                text: qsTr("Try again")
                onClicked: root.history.reload()
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.history.emptyText.length > 0
            textFormat: Text.PlainText
            text: root.history.emptyText
            color: Theme.tertiaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }

        ListView {
            id: versions
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.history
            spacing: Theme.s4
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: ColumnLayout {
                id: version
                required property string label
                required property string timeText
                required property string contentStyled
                required property string spoilerText
                required property var media
                required property var pollOptions

                width: versions.width
                spacing: Theme.s1

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Text {
                        textFormat: Text.PlainText
                        text: version.label
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: version.timeText
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: version.spoilerText.length > 0
                    textFormat: Text.PlainText
                    text: version.spoilerText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.footnote
                    font.italic: true
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: version.contentStyled
                    textFormat: Text.StyledText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                    lineHeight: 1.2
                }
                Repeater {
                    model: version.pollOptions
                    delegate: Text {
                        required property string modelData
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: "○ " + modelData
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Repeater {
                    model: version.media
                    delegate: Text {
                        required property string modelData
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: "▣ " + modelData
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
