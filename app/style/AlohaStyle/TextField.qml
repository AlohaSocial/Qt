// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import AlohaStyle

// libadwaita's entry (a tinted, borderless field with the accent ring when
// focused) or Breeze's line edit (the base colour, framed).
T.TextField {
    id: control
    implicitWidth: implicitBackgroundWidth + leftInset + rightInset
                   || Math.max(contentWidth, placeholder.implicitWidth) + leftPadding + rightPadding
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding,
                             placeholder.implicitHeight + topPadding + bottomPadding)
    padding: 6
    leftPadding: Look.breeze ? 8 : 10
    rightPadding: Look.breeze ? 8 : 10
    color: control.palette.text
    selectionColor: control.palette.highlight
    selectedTextColor: control.palette.highlightedText
    placeholderTextColor: control.palette.placeholderText
    verticalAlignment: TextInput.AlignVCenter

    PlaceholderText {
        id: placeholder
        x: control.leftPadding
        y: control.topPadding
        width: control.width - (control.leftPadding + control.rightPadding)
        height: control.height - (control.topPadding + control.bottomPadding)
        text: control.placeholderText
        font: control.font
        color: control.placeholderTextColor
        verticalAlignment: control.verticalAlignment
        visible: !control.length && !control.preeditText && (!control.activeFocus || control.horizontalAlignment !== Qt.AlignHCenter)
        elide: Text.ElideRight
        renderType: control.renderType
    }

    background: Rectangle {
        implicitWidth: 200
        implicitHeight: Look.controlHeight
        radius: Look.radius
        opacity: control.enabled ? 1 : 0.5
        color: Look.breeze ? control.palette.base
                           : Look.alpha(control.palette.text, control.activeFocus ? 0.08 : 0.10)
        border.width: Look.breeze ? 1 : (control.activeFocus ? 2 : 0)
        border.color: Look.breeze
                      ? (control.activeFocus || control.hovered ? control.palette.highlight
                                                                : Look.alpha(control.palette.text, 0.25))
                      : Look.alpha(control.palette.accent, 0.5)
    }
}
