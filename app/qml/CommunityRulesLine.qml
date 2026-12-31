// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// G95 — "By continuing you agree to the community rules." The whole line is
// the button: a link inside running text is too small a target.
AbstractButton {
    id: root
    padding: Theme.s1
    onClicked: rules.open()
    Accessible.role: Accessible.Link
    Accessible.name: qsTr("By continuing you agree to the %1.").arg(qsTr("community rules"))
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    CommunityRulesDialog {
        id: rules
        parent: Overlay.overlay
        anchors.centerIn: parent
    }
    background: Rectangle {
        radius: 4
        color: "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
    contentItem: Text {
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("By continuing you agree to the %1.")
                  .arg("<font color=\"" + Theme.accent + "\">" + qsTr("community rules") + "</font>")
        textFormat: Text.StyledText
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
}
