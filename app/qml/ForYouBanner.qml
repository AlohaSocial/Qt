// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Above For you: once, what the feed learns from and how to turn that off;
// after that one line while learning is off. The Apple app's words.
Rectangle {
    id: root
    readonly property var forYou: session.pages.forYou
    readonly property bool notice: root.forYou.noticeWanted
    readonly property bool wanted: session.pages.available && (root.notice || root.forYou.learningOff)
    visible: root.wanted
    implicitHeight: root.wanted ? column.implicitHeight + Theme.s3 * 2 : 0
    color: root.notice ? Theme.accentMuted : "transparent"

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s3 }
        spacing: Theme.s1
        Text {
            visible: root.notice
            text: qsTr("About For you")
            color: Theme.label
            font.pointSize: Theme.footnote
            font.bold: true
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: root.notice
                  ? qsTr("For you learns from the hashtags of posts you open, and of posts you favorite, boost, reply to or save. Scrolling quickly past a post counts a little against its hashtags. What it learns stays on your server and is never shown to anyone else. You can change this any time in Settings → Feeds.")
                  : qsTr("Learning is off, so this feed stays as it is. Turn it on in Settings.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: Theme.s2
            Button {
                visible: root.notice
                text: qsTr("Turn off")
                Accessible.name: qsTr("Turn learning off")
                flat: true
                onClicked: root.forYou.acknowledge(false)
            }
            Button {
                visible: root.notice
                text: qsTr("Got it")
                onClicked: root.forYou.acknowledge(true)
            }
            Button {
                visible: !root.notice
                text: qsTr("For you settings")
                flat: true
                onClicked: session.pages.open("interests")
            }
        }
    }
}
