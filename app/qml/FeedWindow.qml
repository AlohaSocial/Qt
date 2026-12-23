// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// G09, G113 — File → New Window: another window onto a feed of your choice,
// beside the main one. Window → Mini Timeline: the same, small and kept
// above other windows, for watching My Feed while doing something else.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    property bool mini: false
    property int choice: 0
    readonly property var feeds: [
        { name: qsTr("My Feed"), model: timelineModel },
        { name: qsTr("Photos"), model: session.photos.model },
        { name: qsTr("Videos"), model: session.video.model },
        { name: qsTr("News"), model: session.news.model }
    ]
    signal mediaRequested(var attachments, int index, string author)

    title: root.mini ? qsTr("Mini Timeline") : root.feeds[root.choice].name
    width: root.mini ? 360 : 560
    height: root.mini ? 520 : 780
    minimumWidth: 300
    minimumHeight: 280
    color: Theme.background
    visible: true
    flags: root.mini ? (Qt.Window | Qt.WindowStaysOnTopHint) : Qt.Window

    onClosing: Qt.callLater(root.destroy)
    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.headerHeight
            color: Theme.background
            visible: !root.mini
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                        height: 1; color: Theme.separator }
            ComboBox {
                anchors { left: parent.left; verticalCenter: parent.verticalCenter; leftMargin: Theme.s3 }
                model: root.feeds.map(f => f.name)
                currentIndex: root.choice
                onActivated: (index) => root.choice = index
                Accessible.name: qsTr("Feed")
            }
        }
        ListView {
            id: list
            focus: true
            // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.
            activeFocusOnTab: true
            currentIndex: -1
            Keys.onPressed: (event) => { if (ListKeys.handle(list, event, session)) event.accepted = true }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.feeds[root.choice].model
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: StatusRow {
                onOpenRequested: (id) => session.openInNewWindow(id)
                onMediaRequested: (a, i, who) => root.mediaRequested(a, i, who)
            }
        }
    }
}
