// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// What another server's export files bring into this account, a video by its
// address, and how far the imports have got. The server does the work in the
// background; the list is asked again while one of them runs.
ServerSection {
    id: root
    readonly property var moving: session.pages.moving
    property var jobs: []
    readonly property bool running: root.jobs.some((job) => job.active)
    /// What was said last about something sent.
    property string said: ""
    property bool sending: false

    onLoadRequested: root.refresh()
    onCleared: { root.jobs = []; root.said = ""; root.sending = false }

    function refresh() {
        // A server without the queue has nothing to list.
        root.moving.imports().finished.connect((ok, data) => { if (ok) root.jobs = data })
    }
    function refused(error, call) { root.sending = false; root.said = ""; root.error = root.moving.reason(call.code, error) }
    function send(kind, file) {
        root.sending = true
        root.said = qsTr("Sending…")
        root.ask(root.moving.bring(kind, file, fetchMedia.checked), () => {
            root.sending = false
            root.said = qsTr("Queued — the imports below say how far it has got.")
            root.refresh()
        }, root.refused)
    }
    function bringVideo() {
        root.sending = true
        root.said = qsTr("Fetching the video…")
        root.ask(root.moving.bringVideo(address.text, fetchMedia.checked), (tally) => {
            root.sending = false
            root.said = tally.already ? qsTr("That video is on your server already.")
                      : tally.imported ? qsTr("The video is among your posts now.") : qsTr("The video could not be brought over.")
            if (tally.imported) address.clear()
        }, root.refused)
    }

    Timer { interval: 3000; repeat: true; running: root.running && root.visible; onTriggered: root.refresh() }

    RowLayout {
        spacing: Theme.s2
        Button {
            text: qsTr("Choose a file…")
            enabled: !root.sending
            onClicked: kindMenu.popup(this, 0, height)
            Menu {
                id: kindMenu
                Repeater {
                    model: root.moving.kinds
                    delegate: MenuItem {
                        required property var modelData
                        text: modelData.title
                        onTriggered: picker.ask(modelData)
                    }
                }
            }
        }
        CheckBox {
            id: fetchMedia
            text: qsTr("Fetch the photos and videos too")
            checked: true
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        TextField {
            id: address
            Layout.fillWidth: true
            placeholderText: qsTr("Address of a video elsewhere")
            Accessible.name: placeholderText
            onAccepted: if (videoButton.enabled) root.bringVideo()
        }
        Button {
            id: videoButton
            text: qsTr("Bring it here")
            enabled: !root.sending && /^https?:\/\/\S+$/.test(address.text.trim())
            onClicked: root.bringVideo()
        }
    }
    SettingsHint {
        visible: root.said.length > 0
        text: root.said
        color: Theme.label
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
    SettingsHint {
        text: qsTr("Lists come as the CSV files Mastodon, Pixelfed, GoToSocial and Akkoma export. Posts and photos are copied, not linked.")
    }

    PageHeading { visible: root.jobs.length > 0; text: qsTr("Imports") }
    Repeater {
        model: root.jobs
        delegate: ColumnLayout {
            id: job
            required property var modelData
            Layout.fillWidth: true
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    text: job.modelData.title
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    text: ({ queued: qsTr("Waiting"), running: qsTr("Running"), done: qsTr("Done"),
                             failed: qsTr("Failed") })[job.modelData.status] || ""
                    color: job.modelData.status === "failed" ? Theme.destructive : Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Button {
                    visible: !job.modelData.active
                    text: qsTr("Clear")
                    Accessible.name: qsTr("Clear %1 from the list").arg(job.modelData.title)
                    flat: true
                    onClicked: root.ask(root.moving.dismissImport(job.modelData.id), (data) => root.jobs = data)
                }
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: job.modelData.active
                indeterminate: job.modelData.total === 0
                to: Math.max(1, job.modelData.total)
                value: job.modelData.done
                Accessible.name: job.modelData.title
            }
            SettingsHint {
                visible: job.modelData.total > 0
                text: qsTr("%1 of %2 done, %3 skipped, %4 failed").arg(job.modelData.done).arg(job.modelData.total)
                          .arg(job.modelData.skipped).arg(job.modelData.failed)
            }
            SettingsHint {
                visible: !job.modelData.active && job.modelData.lines.length > 0
                text: job.modelData.lines.join("\n")
                textFormat: Text.PlainText
            }
        }
    }

    FileDialog {
        id: picker
        property string kind: ""
        function ask(what) {
            picker.kind = what.kind
            picker.title = what.title
            picker.nameFilters = what.filters
            picker.open()
        }
        fileMode: FileDialog.OpenFile
        onAccepted: root.send(picker.kind, picker.selectedFile)
    }
}
