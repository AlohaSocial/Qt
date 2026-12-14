// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 07 §4 — the attachment tray. Each entry carries its own progress and its
// own failure, because each is its own request: one file the server refuses
// must not take the other three or the draft with it.
//
// The description field is in the tray rather than behind a sheet on purpose.
// A field you have to go and find is a field that stays empty.
Rectangle {
    id: root

    implicitHeight: visible ? column.implicitHeight + Theme.s2 * 2 : 0
    radius: Theme.radius
    color: Theme.surfaceRaised

    ColumnLayout {
        id: column
        anchors { fill: parent; margins: Theme.s2 }
        spacing: Theme.s2

        Repeater {
            model: composer.attachments
            delegate: RowLayout {
                id: row
                required property int index
                required property string mediaId
                required property url previewUrl
                required property string description
                required property int state
                required property real progress
                required property string error
                required property bool isVideo
                required property string fileName

                Layout.fillWidth: true
                spacing: Theme.s2

                // The thumbnail, or a placeholder while there is not one yet.
                Rectangle {
                    Layout.preferredWidth: 56
                    Layout.preferredHeight: 56
                    Layout.alignment: Qt.AlignTop
                    radius: 4
                    clip: true
                    color: Theme.surface

                    Image {
                        anchors.fill: parent
                        source: row.previewUrl
                        visible: status === Image.Ready
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: row.previewUrl.toString().length === 0
                        text: row.isVideo ? "▶" : "\u{1F5BC}"
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.title3
                    }
                    // 2 = Ready, 3 = Failed — AttachmentModel::State.
                    Rectangle {
                        anchors.fill: parent
                        visible: row.state !== 2
                        color: Qt.rgba(0, 0, 0, 0.45)
                        Text {
                            anchors.centerIn: parent
                            text: row.state === 3 ? "✕"
                                : row.state === 1 ? "⟳"
                                                  : Math.round(row.progress * 100) + "%"
                            color: "#ffffff"
                            font.pointSize: Theme.caption
                            font.bold: true
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: row.state === 3 ? row.error
                            : row.state === 1 ? qsTr("%1 — the server is still "
                                                     + "processing it")
                                                .arg(row.fileName)
                            : row.fileName
                        color: row.state === 3 ? Theme.destructive
                                               : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideMiddle
                    }

                    TextField {
                        Layout.fillWidth: true
                        enabled: row.state !== 3
                        placeholderText: qsTr("Describe this for people who "
                                              + "can't see it")
                        text: row.description
                        onEditingFinished:
                            composer.attachments.setDescription(row.index, text)
                        color: Theme.label
                        font.pointSize: Theme.caption
                        Accessible.name: qsTr("Description for %1").arg(row.fileName)
                        background: Rectangle {
                            radius: 4
                            color: Theme.surface
                            border.width: row.description.trim().length === 0
                                          && row.state !== 3 ? 1 : 0
                            border.color: Theme.accent
                        }
                    }
                }

                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    visible: row.state === 3
                    text: "↻"
                    onClicked: composer.attachments.retry(row.index)
                    Accessible.name: qsTr("Try this upload again")
                }
                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    text: "✕"
                    onClicked: composer.attachments.remove(row.index)
                    Accessible.name: qsTr("Remove %1").arg(row.fileName)
                }
            }
        }
    }
}
