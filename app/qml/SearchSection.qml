// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A section header inside the search scroller. Its own file because it is
// used five times and an inline Rectangle repeated five times is how five
// section headers stop matching.
Rectangle {
    id: root
    property string title: ""

    implicitHeight: visible ? 30 : 0
    color: Theme.surfaceRaised

    Text {
        anchors {
            left: parent.left
            leftMargin: Theme.s4
            verticalCenter: parent.verticalCenter
        }
        textFormat: Text.PlainText
        text: root.title
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        font.bold: true
    }

    Accessible.role: Accessible.Heading
    Accessible.name: root.title
}
