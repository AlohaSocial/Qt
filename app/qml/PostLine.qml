// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One post in a few lines, for a page that lists posts it only points at: a
// note above, how it begins, and its first picture. A click opens it.
ItemDelegate {
    id: root
    /// The post as the server sent it.
    required property var status
    /// "3 years ago"
    property string note: ""
    readonly property string words: session.pages.excerpt(root.status)
    readonly property var media: root.status.media_attachments || []
    readonly property string picture: root.media.length > 0 && !root.status.sensitive
                                      ? root.media[0].preview_url || "" : ""
    Layout.fillWidth: true
    text: Theme.plain(root.words.length > 0 ? root.words
          : root.media.length > 0 ? qsTr("%n attachment(s)", "", root.media.length)
          : qsTr("A post without words"))
    Accessible.name: root.note.length > 0 ? root.note + ". " + root.text : root.text

    contentItem: RowLayout {
        spacing: Theme.s3
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                visible: root.note.length > 0
                text: root.note
                textFormat: Text.PlainText
                color: Theme.accent
                font.pointSize: Theme.caption
            }
            Text {
                Layout.fillWidth: true
                text: root.status.spoiler_text || root.text
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
        }
        RemoteImage {
            visible: root.picture.length > 0
            Layout.preferredWidth: 48
            Layout.preferredHeight: 48
            source: root.picture
        }
    }
}
