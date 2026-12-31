// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One of a few ways to go on: a picture, what it is, and a line about it.
// The whole card is the button. Texts are drawn as they are, never as markup.
AbstractButton {
    id: root

    property string picture: ""
    property string label: ""
    property string detail: ""
    /// A second, fainter line.
    property string facts: ""
    /// What the picture at the end says happens: "forward" stays in the app,
    /// "external" opens the browser.
    property string leadsTo: "forward"

    padding: Theme.s3
    Accessible.role: Accessible.Button
    Accessible.name: root.label
    Accessible.description: [root.detail, root.facts].filter(Boolean).join(". ")
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        radius: Theme.controlRadius + 2
        color: root.down || root.hovered ? Theme.controlFillHover : Theme.controlFill
        border.width: root.visualFocus ? 2 : 1
        border.color: root.visualFocus ? Theme.accent : Theme.separator
    }
    contentItem: RowLayout {
        spacing: Theme.s3
        Icon {
            visible: root.picture.length > 0
            Layout.preferredWidth: 22
            Layout.preferredHeight: 22
            name: root.picture
            size: 20
            color: Theme.accent
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: root.label
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.body
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: root.detail
                textFormat: Text.PlainText
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: root.facts
                textFormat: Text.PlainText
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
        Icon {
            Layout.preferredWidth: 14
            Layout.preferredHeight: 14
            name: root.leadsTo
            size: 12
            color: Theme.tertiaryLabel
        }
    }
}
