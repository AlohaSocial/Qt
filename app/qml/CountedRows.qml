// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// A heading and what was counted under it, each with its number: hashtags,
// languages, servers. Not there at all when nothing was.
ColumnLayout {
    id: root
    property string title: ""
    /// [{name, value}], the value as it is shown.
    property var rows: []
    Layout.fillWidth: true
    visible: root.rows.length > 0
    spacing: Theme.s1

    PageHeading { visible: root.title.length > 0; text: root.title }
    Repeater {
        model: root.rows
        delegate: RowLayout {
            id: row
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                text: row.modelData.name
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                elide: Text.ElideRight
            }
            Text {
                text: row.modelData.value
                textFormat: Text.PlainText
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
            }
        }
    }
}
