// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One person as a server's answer names them, for the pages that list a few:
// picture, name, handle, and whatever stands at the end. A click opens the
// profile.
ItemDelegate {
    id: root
    /// An Account as the server sent it.
    required property var person
    /// A line under the handle.
    property string note: ""
    default property alias actions: trailing.data
    readonly property string name: root.person.display_name || root.person.username || root.person.acct || ""
    Layout.fillWidth: true
    text: Theme.plain(root.name)
    Accessible.name: root.name + ", @" + root.person.acct

    contentItem: RowLayout {
        spacing: Theme.s2
        Avatar {
            Layout.preferredWidth: 32
            Layout.preferredHeight: 32
            size: 32
            initials: root.name.charAt(0).toUpperCase()
            hue: (root.person.acct || "").length * 37 % 360
            source: root.person.avatar || ""
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text {
                Layout.fillWidth: true
                text: root.name
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: "@" + root.person.acct
                textFormat: Text.PlainText
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideMiddle
            }
            Text {
                Layout.fillWidth: true
                visible: root.note.length > 0
                text: root.note
                textFormat: Text.PlainText
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
        }
        RowLayout { id: trailing; spacing: Theme.s1 }
    }
}
