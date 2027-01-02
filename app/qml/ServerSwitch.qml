// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A switch whose state the server keeps. It shows `value`; turning it asks
// for the change, and `put()` sends the call: the answer becomes the new
// value, a refusal puts the switch back and is said underneath.
ColumnLayout {
    id: root
    property bool value: false
    property alias text: box.text
    property string hint: ""
    property string error: ""
    property bool busy: false
    /// The person turned it. Answer with put(call, read).
    signal turned(bool on)
    /// The server's new state, whole, for a page that keeps more than this.
    signal saved(var data)

    Layout.fillWidth: true
    spacing: 0

    function put(call) {
        root.busy = true
        root.error = ""
        call.finished.connect((ok, data, error) => {
            root.busy = false
            if (ok) root.saved(data)
            else root.error = error
            box.checked = Qt.binding(() => root.value)
        })
    }

    SettingsCheckBox {
        id: box
        enabled: root.enabled && !root.busy
        checked: root.value
        onToggled: root.turned(box.checked)
    }
    SettingsHint { visible: root.hint.length > 0; text: root.hint }
    SettingsHint {
        visible: root.error.length > 0
        text: root.error
        textFormat: Text.PlainText
        color: Theme.destructive
    }
}
