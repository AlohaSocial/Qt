// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import AlohaStyle

// libadwaita's dialog (AdwAlertDialog: rounded, the title centred and bold,
// the buttons below) or Breeze's (a framed window-coloured sheet).
T.Dialog {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding,
                            implicitHeaderWidth, implicitFooterWidth)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding
                             + (implicitHeaderHeight > 0 ? implicitHeaderHeight + spacing : 0)
                             + (implicitFooterHeight > 0 ? implicitFooterHeight + spacing : 0))
    padding: 24
    topPadding: Look.adwaita ? 12 : 16
    background: PopupFrame {
        colors: control.palette
        radius: Look.breeze ? 6 : 14
        fill: Look.breeze ? control.palette.window
                          : (Look.dark ? Qt.lighter(control.palette.base, 1.35) : control.palette.base)
    }
    header: Text {
        textFormat: Text.PlainText
        text: control.title
        visible: control.title !== ""
        elide: Text.ElideRight
        font.bold: true
        font.pointSize: control.font.pointSize * (Look.adwaita ? 1.25 : 1.1)
        color: control.palette.windowText
        horizontalAlignment: Look.adwaita ? Text.AlignHCenter : Text.AlignLeft
        topPadding: 24
        leftPadding: 24
        rightPadding: 24
    }
    footer: DialogButtonBox {
        visible: count > 0
    }
    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, Look.dark ? 0.45 : 0.3) }
    T.Overlay.modeless: Rectangle { color: Qt.rgba(0, 0, 0, 0.12) }
}
