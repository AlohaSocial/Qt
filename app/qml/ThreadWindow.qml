// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// G09 — Open in New Window: a thread in a window of its own, with its own
// list, so the main window's detail column is free for something else.
// Posts opened from it open here; media opens in the main window's viewer.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    property string statusId: ""
    property var model: null
    signal mediaRequested(var attachments, int index, string author)

    title: qsTr("Thread")
    width: 520
    height: 760
    minimumWidth: 360
    minimumHeight: 320
    color: Theme.background
    visible: true

    Component.onCompleted: {
        root.model = session.newThreadModel()
        session.loadThreadInto(root.model, root.statusId)
    }
    onClosing: {
        pane.active = false
        session.releaseThreadModel(root.model)
        root.model = null
        Qt.callLater(root.destroy)
    }

    // Another account may not be able to read it, and must not act on it.
    Connections {
        target: session
        function onLeavingAccount() { root.close() }
    }

    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    Loader {
        id: pane
        anchors.fill: parent
        active: root.model !== null
        sourceComponent: ThreadPane {
            thread: root.model
            inWindow: true
            onCloseRequested: root.close()
            onRetryRequested: session.loadThreadInto(root.model, root.statusId)
            onMediaRequested: (a, i, who) => root.mediaRequested(a, i, who)
        }
    }
}
