// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §10 — the break reminder's length, in Settings → Reading next to the
// other reading choices. Off, 15 minutes … 2 hours; a value set elsewhere
// that is none of those appears as its own "N minutes" entry rather than
// being snapped to the nearest. The change shows at once; if the server
// refuses it, it goes back and a short line says so.
ColumnLayout {
    id: root

    /// session.breakReminderPreference. `var` for the same reason as
    /// BreakReminder.clock: the type reaches QML as a property of the session
    /// context object, not as a registered type.
    required property var preference

    spacing: Theme.s2

    SettingsLabel { text: qsTr("Break reminder") }

    ComboBox {
        id: choice
        Layout.fillWidth: true
        textRole: "label"
        valueRole: "minutes"
        model: root.preference.choices
        Accessible.name: qsTr("Break reminder")
        onActivated: root.preference.setMinutes(choice.currentValue)

        // Set imperatively rather than bound: picking an entry assigns
        // currentIndex itself, and the list can gain or lose the extra
        // "N minutes" entry, so the index is re-read whenever the value or
        // the list changes.
        function sync() { choice.currentIndex = root.preference.currentIndex }
        Component.onCompleted: choice.sync()
        onModelChanged: choice.sync()
        Connections {
            target: root.preference
            function onMinutesChanged() { choice.sync() }
        }
    }

    SettingsHint {
        text: qsTr("Suggest a break after this long without one. You can "
                   + "always dismiss it and keep scrolling.")
    }

    Text {
        Layout.fillWidth: true
        visible: root.preference.errorText.length > 0
        textFormat: Text.PlainText
        text: root.preference.errorText
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
