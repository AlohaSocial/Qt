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
    /// Only the warning, not what it warns of.
    property bool folded: false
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
            // Round like every other avatar (image://round, not a clip).
            Avatar {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                size: 40
                initials: (root.card.author || "?").charAt(0).toUpperCase()
                hue: (root.card.handle || "").length * 37 % 360
                source: root.card.avatar || ""
            }
            ColumnLayout {
                spacing: 0
                Text { textFormat: Text.PlainText; text: root.card.author || ""; color: Theme.label; font.pointSize: Theme.body; font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; text: root.card.handle || ""; color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            }
        }
        // A content warning stands first; Quick Look leaves the rest to the
        // post itself.
        Text {
            Layout.fillWidth: true
            visible: (root.card.warning || "").length > 0
            textFormat: Text.PlainText
            text: root.card.warning || ""
            wrapMode: Text.Wrap
            color: Theme.label
            font.pointSize: Theme.body
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            visible: !root.folded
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
            textFormat: Text.PlainText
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
