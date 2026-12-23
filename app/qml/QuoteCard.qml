// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// G32 — the post a post quotes, drawn small inside it: who wrote it, when,
// its warning or its first lines, and its first picture. A click opens it.
// A quoted post behind a warning shows the warning, not the words; a
// sensitive picture is left out rather than covered — opening the post is
// one click and the post has both.
Rectangle {
    id: root

    /// TimelineModel's QuoteRole with state "shown".
    required property var quote
    /// Settings → Reading → Always show sensitive media.
    property bool showSensitive: false
    signal openRequested(string statusId)

    implicitHeight: column.implicitHeight + Theme.s3 * 2
    radius: Theme.radius
    color: hover.hovered ? Theme.surface : "transparent"
    border.width: 1
    border.color: Theme.separator

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Quoted post by %1").arg(root.quote.authorName)

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top
                  margins: Theme.s3 }
        spacing: Theme.s2

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            Avatar {
                initials: root.quote.avatarInitials
                hue: root.quote.avatarHue
                source: root.quote.avatarUrl
                size: 22
            }
            Text {
                textFormat: Text.PlainText
                text: root.quote.authorName
                color: Theme.label
                font.pointSize: Theme.footnote
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.maximumWidth: 160
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.quote.handle
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideMiddle
            }
            Text {
                textFormat: Text.PlainText
                text: root.quote.timeAgo
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.quote.hasContentWarning
            textFormat: Text.PlainText
            text: root.quote.spoilerText
            color: Theme.label
            font.pointSize: Theme.footnote
            font.weight: Font.Medium
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            visible: !root.quote.hasContentWarning
            text: root.quote.contentStyled
            textFormat: Text.StyledText
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            lineHeight: 1.2
            linkColor: Theme.accent
        }
        RemoteImage {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(160, width * 9 / 16)
            visible: root.quote.mediaUrl.length > 0 && !root.quote.hasContentWarning
                     && (!root.quote.sensitive || root.showSensitive)
            source: visible ? root.quote.mediaUrl : ""
            preview: visible ? root.quote.mediaPreview : ""
            previewSize: root.quote.mediaPreviewSize || Qt.size(0, 0)
            blurHash: root.quote.mediaBlurHash
            aspect: 16 / 9
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.openRequested(root.quote.statusId) }
    KeyboardPress { onPressed: root.openRequested(root.quote.statusId) }
}
