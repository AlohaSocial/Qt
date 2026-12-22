// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// G32 — the preview of the page a post links to: its picture, where it is
// from, its title and a line of description. Drawn only where the post has
// no media of its own. A click goes where the link goes. On a post marked
// sensitive the picture is covered like the post's own media would be.
Rectangle {
    id: root

    /// TimelineModel's CardRole: {url, title, description, host, image,
    /// blurHash, aspect}.
    required property var card
    property bool covered: false
    signal activated(string url)
    signal revealRequested()

    implicitHeight: column.implicitHeight
    radius: Theme.radius
    color: hover.hovered ? Theme.surfaceRaised : Theme.surface
    border.width: 1
    border.color: Theme.separator
    clip: true

    Accessible.role: Accessible.Link
    Accessible.name: root.card.title + ", " + root.card.host

    ColumnLayout {
        id: column
        width: parent.width
        spacing: 0

        RemoteImage {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(180, width / root.card.aspect)
            visible: root.card.image.length > 0
            source: root.covered ? "" : root.card.image
            blurHash: root.card.blurHash
            aspect: root.card.aspect
            radius: 0
            Rectangle {
                anchors.centerIn: parent
                visible: root.covered
                width: reveal.implicitWidth + Theme.s4
                height: reveal.implicitHeight + Theme.s2
                radius: 14
                color: Qt.rgba(0, 0, 0, 0.6)
                Text {
                    id: reveal
                    anchors.centerIn: parent
                    text: qsTr("Sensitive — click to show")
                    color: "white"
                    font.pointSize: Theme.caption
                }
                Accessible.role: Accessible.Button
                Accessible.name: reveal.text
                KeyboardPress { enabled: root.covered; onPressed: root.revealRequested() }
            }
            TapHandler {
                enabled: root.covered
                gesturePolicy: TapHandler.ReleaseWithinBounds
                onTapped: root.revealRequested()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s3
            spacing: 2
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.card.host
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.card.title
                color: Theme.label
                font.pointSize: Theme.footnote
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: root.card.description.length > 0
                textFormat: Text.PlainText
                text: root.card.description
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.activated(root.card.url) }
    KeyboardPress { onPressed: root.activated(root.card.url) }
}
