// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Under a video on its own page: how many watched and what kind of thing it
// is, its chapters, and how to support whoever made it. Each part is there
// only when the server says it.
ColumnLayout {
    id: root
    property var facts: []
    /// [{start, clock, title}]
    property var chapters: []
    /// Styled text with the links in it.
    property string support: ""
    property real position: 0
    /// The chapter playing now.
    readonly property int current: {
        let at = -1
        for (let i = 0; i < root.chapters.length; ++i) if (root.position >= root.chapters[i].start) at = i
        return at
    }
    signal seek(real seconds)
    Layout.fillWidth: true
    spacing: Theme.s2

    Text {
        Layout.fillWidth: true
        visible: root.facts.length > 0
        text: root.facts.join(" · ")
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.chapters.length > 0
        spacing: 0
        PageHeading { text: qsTr("Chapters") }
        Repeater {
            model: root.chapters
            delegate: ItemDelegate {
                id: chapter
                required property var modelData
                required property int index
                Layout.fillWidth: true
                text: Theme.plain(chapter.modelData.title)
                Accessible.name: qsTr("%1, at %2").arg(chapter.modelData.title).arg(chapter.modelData.clock)
                Accessible.description: qsTr("Jumps the video there")
                onClicked: root.seek(chapter.modelData.start)
                contentItem: RowLayout {
                    spacing: Theme.s3
                    Text {
                        textFormat: Text.PlainText
                        Layout.preferredWidth: 52
                        text: chapter.modelData.clock
                        color: Theme.accent
                        font.pointSize: Theme.footnote
                        font.features: ({ "tnum": 1 })
                    }
                    Text {
                        Layout.fillWidth: true
                        text: chapter.text
                        textFormat: Text.PlainText
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: chapter.index === root.current
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.support.length > 0
        spacing: Theme.s1
        PageHeading { text: qsTr("Support the author") }
        Text {
            Layout.fillWidth: true
            text: root.support
            textFormat: Text.StyledText
            color: Theme.secondaryLabel
            linkColor: Theme.accent
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
            onLinkActivated: (link) => session.openUrl(link)
        }
    }
}
