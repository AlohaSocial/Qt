// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// 05 §8 — a hashtag row. No sparkline: Nextcloud Social's history carries a
// single bucket, and a line drawn through one point is a fiction. No
// participant count either, for the same reason — `accounts` is always 0.
Rectangle {
    id: root
    property string tagName: ""
    property string detail: ""
    signal activated()

    implicitHeight: 48
    color: hover.hovered ? Theme.surfaceRaised : "transparent"

    Accessible.role: Accessible.Link
    Accessible.name: root.tagName

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.activated() }
    KeyboardPress { onPressed: root.activated() }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    RowLayout {
        anchors {
            fill: parent
            leftMargin: Theme.s4
            rightMargin: Theme.s4
        }
        spacing: Theme.s3

        Text {
            text: "#"
            color: Theme.accent
            font.pointSize: Theme.title3
            font.bold: true
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.tagName
                color: Theme.label
                font.pointSize: Theme.footnote
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: root.detail.length > 0
                textFormat: Text.PlainText
                text: root.detail
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
        }
    }
}
