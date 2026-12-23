// SPDX-License-Identifier: GPL-3.0-or-later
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
    /// The composer's, or a conversation's.
    property var attachments: composer.attachments

    implicitHeight: visible ? column.implicitHeight + Theme.s2 * 2 : 0
    radius: Theme.radius
    color: Theme.surfaceRaised

    ColumnLayout {
        id: column
        anchors { fill: parent; margins: Theme.s2 }
        spacing: Theme.s2

        Repeater {
            model: root.attachments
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
                required property url localPath
                readonly property bool isLocal: localPath.toString().length > 0
                /// G98 — a description asked of the Nextcloud Assistant.
                property int describing: 0
                property bool drafted: false
                Connections {
                    target: session.nextcloud
                    function onAssistantFinished(request, ok, text, error) {
                        if (request !== row.describing) return
                        row.describing = 0
                        if (ok && text.length > 0) {
                            root.attachments.setDescription(row.index, text)
                            row.drafted = true
                        } else {
                            session.toast(error)
                        }
                    }
                }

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
                    Icon {
                        anchors.centerIn: parent
                        visible: row.previewUrl.toString().length === 0
                        name: row.isVideo ? "videos" : "photos"
                        fallback: row.isVideo ? "▶" : "▣"
                        color: Theme.tertiaryLabel
                        size: 22
                    }
                    // 2 = Ready, 3 = Failed — AttachmentModel::State.
                    Rectangle {
                        anchors.fill: parent
                        visible: row.state !== 2
                        color: Qt.rgba(0, 0, 0, 0.45)
                        Icon {
                            anchors.centerIn: parent
                            visible: row.state === 3 || row.state === 1
                            name: row.state === 3 ? "close" : "refresh"
                            fallback: row.state === 3 ? "✕" : "⟳"
                            color: "#ffffff"
                            size: 16
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: row.state !== 3 && row.state !== 1
                            textFormat: Text.PlainText
                            text: Math.round(row.progress * 100) + "%"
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
                        textFormat: Text.PlainText
                        text: row.state === 3 ? row.error
                            : row.state === 1 ? qsTr("%1 — the server is still "
                                                     + "processing it")
                                                .arg(row.fileName)
                            : row.fileName
                        color: row.state === 3 ? Theme.destructive
                                               : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        elide: row.state === 3 ? Text.ElideNone : Text.ElideMiddle
                        wrapMode: row.state === 3 ? Text.Wrap : Text.NoWrap
                    }

                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("Describe this for people who "
                                              + "can't see it")
                        text: row.description
                        // As it is typed: a field left by pressing Post, or
                        // while the file is still uploading, counts too.
                        onTextEdited: root.attachments.setDescription(row.index, text)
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
                    // G50 — a filter and the focal point.
                    Text {
                        visible: !row.isVideo && row.isLocal && row.state !== 3
                        text: qsTr("Edit picture")
                        color: Theme.accent
                        font.pointSize: Theme.caption
                        Accessible.role: Accessible.Link
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        Accessible.name: text
                        TapHandler { onTapped: editor.edit(row.index, row.localPath) }
                        KeyboardPress { onPressed: editor.edit(row.index, row.localPath) }
                    }
                    // G98 — asked only when pressed; the text is a draft to check.
                    Text {
                        Layout.fillWidth: true
                        visible: row.drafted || (!row.isVideo && row.isLocal
                                 && row.description.trim().length === 0
                                 && session.nextcloud.assistantCan("core:analyze-images"))
                        textFormat: Text.PlainText
                        text: row.drafted ? qsTr("Drafted by your Nextcloud Assistant — please check it.")
                              : row.describing > 0 ? qsTr("Your Nextcloud Assistant is looking…")
                              : qsTr("Describe with your Nextcloud Assistant")
                        color: row.drafted || row.describing > 0 ? Theme.secondaryLabel : Theme.accent
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                        Accessible.role: row.drafted ? Accessible.StaticText : Accessible.Link
                        HoverHandler { cursorShape: !row.drafted && row.describing === 0 ? Qt.PointingHandCursor : Qt.ArrowCursor }
                        Accessible.name: text
                        KeyboardPress {
                            id: press
                            enabled: !row.drafted && row.describing === 0
                            onPressed: row.describing = session.nextcloud.describeImage(row.localPath)
                        }
                        TapHandler {
                            enabled: !row.drafted && row.describing === 0
                            onTapped: press.pressed()
                        }
                    }
                }

                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    visible: row.state === 3
                    text: "↻"
                    contentItem: Icon { name: "refresh"; fallback: "↻"; size: 16; color: Theme.label }
                    onClicked: root.attachments.retry(row.index)
                    Accessible.name: qsTr("Try again")
                    ToolTip.text: qsTr("Try again")
                    ToolTip.visible: hovered
                }
                ToolButton {
                    Layout.alignment: Qt.AlignTop
                    text: "✕"
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                    onClicked: root.attachments.remove(row.index)
                    Accessible.name: qsTr("Remove %1").arg(row.fileName)
                }
            }
        }
    }

    MediaEditor { id: editor; attachments: root.attachments }
}
