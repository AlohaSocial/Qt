// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// G39, G41 — one post as a self-contained card: who, what, when, where.
// The share image renders it; Quick Look shows it.
Rectangle {
    id: root
    /// SessionController::statusCard()
    property var card: ({})
    property bool branded: false
    implicitHeight: column.implicitHeight + Theme.s4 * 2
    radius: 14
    color: Theme.surface
    border.width: 1
    border.color: Theme.separator

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s4 }
        spacing: Theme.s2
        RowLayout {
            spacing: Theme.s2
            Rectangle {
                Layout.preferredWidth: 40; Layout.preferredHeight: 40; radius: 20
                color: Theme.accentMuted
                clip: true
                Text {
                    anchors.centerIn: parent
                    text: (root.card.author || "?").charAt(0).toUpperCase()
                    color: Theme.accent
                    font.pointSize: Theme.body
                    font.weight: Font.DemiBold
                }
                RemoteImage {
                    anchors.fill: parent
                    visible: (root.card.avatar || "").length > 0
                    source: root.card.avatar || ""
                }
            }
            ColumnLayout {
                spacing: 0
                Text { text: root.card.author || ""; color: Theme.label; font.pointSize: Theme.body; font.weight: Font.DemiBold }
                Text { text: root.card.handle || ""; color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            }
        }
        Text {
            Layout.fillWidth: true
            text: root.card.styled || ""
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            color: Theme.label
            linkColor: Theme.accent
            font.pointSize: Theme.body * 1.1
            font.family: Theme.bodyFamily
            lineHeight: 1.3
        }
        Text {
            Layout.fillWidth: true
            text: [root.card.date, root.card.server].filter(s => s).join("  ·  ")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
        Text {
            visible: root.branded
            text: "Aloha Social"
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            font.weight: Font.DemiBold
        }
    }
}
