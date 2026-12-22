// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The window every page for Nextcloud Social's own features is built in: one
// scrolling ServerSection. It closes when another account is shown, as what
// it holds is the last one's.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    width: 600
    height: 720
    minimumWidth: 400
    minimumHeight: 320
    color: Theme.background

    default property alias content: section.content
    property alias pending: section.pending
    property alias error: section.error
    /// The whole page takes the Nextcloud login.
    property alias nextcloudOnly: section.nextcloudOnly
    property alias nextcloudReason: section.nextcloudReason
    /// Asked for on opening and on trying again.
    signal loadRequested()

    function present() {
        root.show()
        root.raise()
        root.requestActivate()
        root.reload()
    }
    function reload() { section.reload() }
    function ask(call, done, failed) { section.ask(call, done, failed) }

    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }
    Connections {
        target: session
        // Connected while the page was waiting for it.
        function onNextcloudLoginChanged() { if (root.visible && root.nextcloudOnly) root.reload() }
    }

    ScrollView {
        id: scroller
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: scroller.availableWidth - Theme.s5 * 2
            x: Theme.s5
            y: Theme.s4
            spacing: Theme.s3

            ServerSection {
                id: section
                automatic: false
                spacing: Theme.s3
                onLoadRequested: root.loadRequested()
                onCleared: root.close()
            }
            Item { implicitHeight: Theme.s5 }
        }
    }
}
