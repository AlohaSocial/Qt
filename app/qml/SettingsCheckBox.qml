// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Preserve the native checkbox, including its indicator and focus behavior.
// A narrow Settings page needs wrapped explanations instead of an ellipsis.
CheckBox {
    id: root
    Layout.fillWidth: true
    Layout.minimumWidth: 0

    readonly property var label: contentItem
    Binding {
        target: root.label
        property: "wrapMode"
        value: Text.Wrap
        when: root.label && typeof root.label.wrapMode !== "undefined"
    }
    Binding {
        target: root.label
        property: "elide"
        value: Text.ElideNone
        when: root.label && typeof root.label.elide !== "undefined"
    }
}
