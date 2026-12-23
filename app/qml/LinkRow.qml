// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G73, G74 — a link people are sharing: its title, where it is from, a
// line of what it says. Opens in the browser.
Rectangle {
    id: root
    required property var modelData
    implicitHeight: column.implicitHeight + Theme.s3 * 2
    color: hover.hovered ? Theme.controlFill : "transparent"
    Accessible.role: Accessible.Link
    Accessible.name: root.modelData.title
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: session.activateLink(root.modelData.url, "url") }
    KeyboardPress { onPressed: session.activateLink(root.modelData.url, "url") }
    RowLayout {
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s3
        RemoteImage {
            Layout.preferredWidth: 64
            Layout.preferredHeight: 48
            visible: root.modelData.image.length > 0
            source: root.modelData.image
        }
        ColumnLayout {
            id: column
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.modelData.provider || root.modelData.url.replace(/^https?:\/\//, "").split("/")[0]
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.modelData.title
                color: Theme.label
                font.pointSize: Theme.footnote
                font.bold: true
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            // G25 — Nextcloud Social: the posts that share this link.
            Button {
                visible: session.isNextcloud()
                text: qsTr("Posts sharing this")
                flat: true
                font.pointSize: Theme.caption
                onClicked: session.openFeed("api/v1/timelines/link?url=" + encodeURIComponent(root.modelData.url),
                                            root.modelData.title)
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                textFormat: Text.PlainText
                text: root.modelData.description
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }
}
