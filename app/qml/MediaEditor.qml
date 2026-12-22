// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G50 — a picture before it is posted: a filter (Apple's eight) and the
// focal point, where the subject is, so servers and apps crop around it.
Popup {
    id: root
    /// The composer's, or a conversation's.
    property var attachments: composer.attachments
    property int row: -1
    property url source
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

    function edit(row, file) {
        root.row = row
        root.source = file
        root.filter = root.attachments.filterOf(row)
        root.focusPoint = root.attachments.focusOf(row)
        root.previews = root.attachments.filterPreviews(row)
        root.open()
    }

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
                        root.attachments.setFocus(root.row, x, y)
                    }
                }
                HoverHandler { cursorShape: Qt.CrossCursor }
                // The same with the arrow keys, a twentieth at a time.
                activeFocusOnTab: true
                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Where the subject is")
                Accessible.description: qsTr("The arrow keys move the mark.")
                Accessible.focusable: true
                function nudge(dx, dy) {
                    const clamp = (v) => Math.max(-1, Math.min(1, v))
                    root.focusPoint = Qt.point(clamp(root.focusPoint.x + dx), clamp(root.focusPoint.y + dy))
                    composer.attachments.setFocus(root.row, root.focusPoint.x, root.focusPoint.y)
                }
                Keys.onLeftPressed: painted.nudge(-0.1, 0)
                Keys.onRightPressed: painted.nudge(0.1, 0)
                Keys.onUpPressed: painted.nudge(0, 0.1)
                Keys.onDownPressed: painted.nudge(0, -0.1)
                Rectangle {
                    anchors.fill: parent
                    visible: painted.activeFocus
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.accent
                }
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
                        KeyboardPress {
                            id: press
                            onPressed: {
                                root.filter = choice.modelData.name
                                root.attachments.applyFilter(root.row, choice.modelData.name)
                            }
                        }
                        TapHandler {
                            onTapped: press.pressed()
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: root.names[choice.modelData.name] || choice.modelData.name
                        Accessible.checked: root.filter === choice.modelData.name
                    }
                    Text {
                        width: 64
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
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
