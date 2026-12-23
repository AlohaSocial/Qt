// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// The people an Instagram archive says you followed, looked up on the
// fediverse a few at a time, and following those who are there.
ServerSection {
    id: root
    readonly property var moving: session.pages.moving
    /// SwitchService::PROBE_BATCH
    readonly property int batch: 25
    /// The names in the archive; null before one was read.
    property var handles: null
    property int checked: 0
    property var found: []
    property bool asked: false
    readonly property bool looking: !!root.handles && root.checked < root.handles.length && root.error.length === 0
    signal queued()
    nextcloudOnly: true
    nextcloudReason: qsTr("Looking people up goes through your Nextcloud. Connect it to do it here.")
    onCleared: root.forget()
    onLoadRequested: if (root.handles && root.checked < root.handles.length && root.pending === 0) root.lookFurther()

    function forget() { root.handles = null; root.checked = 0; root.found = []; root.asked = false }
    function read(file) {
        root.forget()
        root.ask(root.moving.peopleIn(file), (list) => { root.handles = list; root.lookFurther() },
                 (error, call) => root.error = root.moving.reason(call.code, error))
    }
    function lookFurther() {
        const of = root.handles
        if (root.checked >= of.length) return
        root.ask(root.moving.findPeople(of.slice(root.checked, root.checked + root.batch)), (data) => {
            if (root.handles !== of) return
            root.found = root.found.concat(data.found)
            // Counted by what the server says it looked at; none would not end.
            root.checked = data.checked > 0 ? root.checked + data.checked : of.length
            root.lookFurther()
        })
    }

    Button {
        text: qsTr("Find people from an Instagram archive…")
        enabled: root.pending === 0
        onClicked: picker.open()
    }
    SettingsHint {
        visible: !!root.handles
        text: !root.handles ? "" : root.handles.length === 0 ? qsTr("There is nobody in that archive.")
            : root.looking ? qsTr("Looked up %1 of %2…").arg(root.checked).arg(root.handles.length)
            : root.found.length === 0 ? qsTr("%n handle(s) found in the archive, none of them on the fediverse yet.", "", root.handles.length)
            : qsTr("%1 of %2 are on the fediverse.").arg(root.found.length).arg(root.handles.length)
        color: Theme.label
    }
    Button {
        visible: root.found.length > 0 && !root.looking
        text: root.asked ? qsTr("Asked for; the imports above say how far it got") : qsTr("Follow them all")
        enabled: !root.asked && root.pending === 0
        onClicked: root.ask(root.moving.follow(root.found.map((person) => person.handle)),
                            () => { root.asked = true; root.queued() },
                            (error, call) => root.error = root.moving.reason(call.code, error))
    }
    Repeater {
        model: root.found
        delegate: PersonLine {
            id: line
            required property var modelData
            person: ({ display_name: line.modelData.name, acct: line.modelData.handle, avatar: line.modelData.avatar })
            onClicked: { session.raiseRequested(); session.profile.openHandle(line.modelData.handle) }
        }
    }
    SettingsHint {
        text: qsTr("The archive is read for the handles people wrote in their profiles. Nothing from it is kept.")
    }

    FileDialog {
        id: picker
        title: qsTr("Find people from an Instagram archive")
        nameFilters: [qsTr("ZIP archives (*.zip)"), qsTr("All files (*)")]
        fileMode: FileDialog.OpenFile
        onAccepted: root.read(picker.selectedFile)
    }
}
