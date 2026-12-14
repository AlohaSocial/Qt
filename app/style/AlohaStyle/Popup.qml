// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

T.Popup {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)
    padding: 12
    background: PopupFrame { colors: control.palette }
    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, Look.dark ? 0.45 : 0.3) }
    T.Overlay.modeless: Rectangle { color: "transparent" }
}
