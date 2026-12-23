// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G39 — Read as article: a thread's posts by its author, one after another,
// in a calm column with nothing else on the page.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Reader")
    width: 760
    height: 820
    minimumWidth: 420
    minimumHeight: 360
    color: Theme.background

    property var article: ({})
    property bool serif: Theme.serifBody

    function openThread() {
        root.article = session.threadArticle()
        root.show(); root.raise(); root.requestActivate()
    }

    Shortcut { sequences: [StandardKey.Close, "Escape"]; onActivated: root.close() }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: Math.min(scroll.availableWidth - Theme.s6 * 2, 640)
            x: (scroll.availableWidth - width) / 2
            y: Theme.s6
            spacing: Theme.s4

            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        textFormat: Text.PlainText
                        text: root.article.author || ""
                        color: Theme.label
                        font.pointSize: Theme.title1
                        font.weight: Font.DemiBold
                        font.family: root.serif ? Theme.serifFamily : Qt.application.font.family
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: [root.article.handle,
                               root.article.minutes ? qsTr("%n min read", "", root.article.minutes) : "",
                               root.article.count > 1 ? qsTr("%n posts", "", root.article.count) : ""]
                              .filter(s => s).join("  ·  ")
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.footnote
                    }
                }
                Item { Layout.fillWidth: true }
                Button {
                    flat: true
                    text: root.serif ? qsTr("Sans") : qsTr("Serif")
                    onClicked: root.serif = !root.serif
                    Accessible.name: qsTr("Switch the typeface")
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }

            Repeater {
                model: root.article.paragraphs || []
                delegate: Text {
                    required property string modelData
                    Layout.fillWidth: true
                    text: modelData
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    color: Theme.label
                    linkColor: Theme.accent
                    font.pointSize: Theme.body * 1.2
                    font.family: root.serif ? Theme.serifFamily : Qt.application.font.family
                    lineHeight: 1.45
                    onLinkActivated: (href) => session.openContentLink(href)
                    HoverHandler { cursorShape: parent.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
            Item { implicitHeight: Theme.s6 }
        }
    }
}
