// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G50 — a picture before it is posted: a filter (Apple's eight) and the
// focal point, where the subject is, so servers and apps crop around it.
Popup {
    id: root
    property int row: -1
    property string localPath: ""
    property var previews: []
    property string filter: "original"
    property point focusPoint: Qt.point(0, 0)
    readonly property var names: ({
        original: qsTr("Original"), mono: qsTr("Mono"), noir: qsTr("Noir"), warm: qsTr("Warm"),
        cool: qsTr("Cool"), vivid: qsTr("Vivid"), faded: qsTr("Faded"), sepia: qsTr("Sepia") })

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(640, (parent ? parent.width : 640) - Theme.s5)
    padding: Theme.s4

    function edit(row, localPath) {
        root.row = row
        root.localPath = localPath
        root.filter = composer.attachments.filterOf(row)
        root.focusPoint = composer.attachments.focusOf(row)
        root.previews = composer.attachments.filterPreviews(row)
        root.open()
    }
    readonly property url source: root.localPath.length === 0 ? ""
                                  : root.localPath.startsWith("file:") ? root.localPath : "file://" + root.localPath

    ColumnLayout {
        width: parent.width
        spacing: Theme.s3
        Text { text: qsTr("Edit Picture"); color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 320
            Image {
                id: picture
                anchors.fill: parent
                source: root.source
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                sourceSize: Qt.size(1200, 1200)
            }
            // The focal point: click where the subject is.
            Item {
                id: painted
                x: (picture.width - picture.paintedWidth) / 2
                y: (picture.height - picture.paintedHeight) / 2
                width: picture.paintedWidth
                height: picture.paintedHeight
                Rectangle {
                    x: (root.focusPoint.x + 1) / 2 * painted.width - width / 2
                    y: (1 - root.focusPoint.y) / 2 * painted.height - height / 2
                    width: 30; height: 30; radius: 15
                    color: "transparent"
                    border.width: 2
                    border.color: "white"
                    Rectangle { anchors.centerIn: parent; width: 6; height: 6; radius: 3; color: "white" }
                    Rectangle { anchors.fill: parent; anchors.margins: -1; radius: 16; color: "transparent"
                                border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.5) }
                }
                TapHandler {
                    onTapped: (point) => {
                        const x = point.position.x / painted.width * 2 - 1
                        const y = 1 - point.position.y / painted.height * 2
                        root.focusPoint = Qt.point(x, y)
                        composer.attachments.setFocus(root.row, x, y)
                    }
                }
                HoverHandler { cursorShape: Qt.CrossCursor }
            }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Click where the subject is, so a cropped preview keeps it in view.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.s2
            Repeater {
                model: root.previews
                delegate: Column {
                    id: choice
                    required property var modelData
                    spacing: 2
                    Rectangle {
                        width: 64; height: 64; radius: 8
                        color: "transparent"
                        border.width: root.filter === choice.modelData.name ? 2 : 0
                        border.color: Theme.accent
                        Image {
                            anchors { fill: parent; margins: 3 }
                            source: choice.modelData.url
                            fillMode: Image.PreserveAspectCrop
                            cache: false
                        }
                        TapHandler {
                            onTapped: {
                                root.filter = choice.modelData.name
                                composer.attachments.applyFilter(root.row, choice.modelData.name)
                            }
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: root.names[choice.modelData.name] || choice.modelData.name
                        Accessible.checked: root.filter === choice.modelData.name
                    }
                    Text {
                        width: 64
                        horizontalAlignment: Text.AlignHCenter
                        text: root.names[choice.modelData.name] || choice.modelData.name
                        color: root.filter === choice.modelData.name ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Done"); highlighted: true; onClicked: root.close() }
        }
    }
}
