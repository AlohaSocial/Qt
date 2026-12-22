// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// After "Show fewer like this": what happens now, and the way back for as
// long as it stands there.
Rectangle {
    id: root
    visible: session.pages.forYou.canUndo
    z: 10
    implicitWidth: row.implicitWidth + Theme.s4 * 2
    implicitHeight: row.implicitHeight + Theme.s2 * 2
    radius: height / 2
    color: Theme.surfaceRaised
    border.color: Theme.separator

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: Theme.s2
        Text {
            text: qsTr("You'll see fewer posts like that.")
            color: Theme.label
            font.pointSize: Theme.footnote
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        Button {
            text: qsTr("Undo")
            Accessible.name: qsTr("Undo show fewer like this")
            flat: true
            onClicked: session.pages.forYou.undo()
        }
    }
}
