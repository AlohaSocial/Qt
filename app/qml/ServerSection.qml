// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One part of a page the server answers for: what is under way and what went
// wrong stand above it, and where the Nextcloud login is needed and missing,
// one line says so in its place. It asks when it is first seen, and again
// when another account is shown.
ColumnLayout {
    id: root
    default property alias content: column.data
    /// Requests under way.
    property int pending: 0
    property string error: ""
    /// All of it takes the Nextcloud login.
    property bool nextcloudOnly: false
    property string nextcloudReason: qsTr("This needs a connection to the Nextcloud your account lives on.")
    /// Loads by itself once it is on screen; a window that loads when it is
    /// brought up turns this off.
    property bool automatic: true
    property bool fresh: true
    readonly property bool allowed: session.pages.available
                                    && (!root.nextcloudOnly || session.nextcloudLoginAvailable)
    signal loadRequested()
    /// What it holds belongs to an account no longer shown.
    signal cleared()

    Layout.fillWidth: true
    spacing: Theme.s2

    function reload() {
        root.error = ""
        if (root.allowed) root.loadRequested()
    }
    /// Sends a call and hands its answer to `done`; a failure is shown above
    /// the part, or given to `failed` where the page says it itself.
    function ask(call, done, failed) {
        root.pending += 1
        call.finished.connect((ok, data, error) => {
            root.pending -= 1
            if (ok) {
                root.error = ""
                if (done) done(data)
            } else if (failed) {
                failed(error, call)
            } else {
                root.error = error
            }
        })
    }
    function loadOnce() {
        if (root.automatic && root.fresh && root.visible && root.allowed) {
            root.fresh = false
            root.reload()
        }
    }

    onVisibleChanged: root.loadOnce()
    onAllowedChanged: { root.fresh = true; root.loadOnce() }
    Component.onCompleted: root.loadOnce()
    Connections {
        target: session.pages
        function onAccountChanged() {
            root.pending = 0
            root.error = ""
            root.cleared()
            root.fresh = true
            root.loadOnce()
        }
    }

    NextcloudNeeded {
        visible: root.nextcloudOnly && !session.nextcloudLoginAvailable
        reason: root.nextcloudReason
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.error.length > 0
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            text: root.error
            textFormat: Text.PlainText
            color: Theme.destructive
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        Button { text: qsTr("Try again"); flat: true; onClicked: root.reload() }
    }
    BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredHeight: 28
        Layout.preferredWidth: 28
        visible: root.pending > 0
        running: visible
    }
    ColumnLayout {
        id: column
        Layout.fillWidth: true
        visible: !root.nextcloudOnly || session.nextcloudLoginAvailable
        spacing: root.spacing
    }
}
