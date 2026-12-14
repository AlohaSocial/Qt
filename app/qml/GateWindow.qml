// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    width: 900
    height: 560
    visible: true
    title: qsTr("Aloha Social — video gate")
    color: "#101010"

    MpvGate {
        anchors.fill: parent
        videoSource: gateVideoSource
    }
}
