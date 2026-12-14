// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

// libadwaita's view switcher (a toggle group in a tinted trough) or
// Breeze's tab bar (tabs over a hairline).
T.TabBar {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    spacing: Look.adwaita ? 2 : 0
    padding: Look.adwaita ? 3 : 0
    contentItem: ListView {
        model: control.contentModel
        currentIndex: control.currentIndex
        spacing: control.spacing
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.AutoFlickIfNeeded
        snapMode: ListView.SnapToItem
        highlightMoveDuration: 0
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: 40
        preferredHighlightEnd: width - 40
    }
    background: Rectangle {
        radius: Look.adwaita ? 9 : 0
        color: Look.adwaita ? Look.alpha(control.palette.windowText, 0.08) : "transparent"
        Rectangle {
            visible: Look.breeze
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Look.alpha(control.palette.windowText, 0.2)
        }
    }
}
