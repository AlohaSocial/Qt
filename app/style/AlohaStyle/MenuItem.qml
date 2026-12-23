// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import QtQuick.Shapes
import AlohaStyle

T.MenuItem {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    padding: 6
    horizontalPadding: 12
    spacing: 8
    icon.width: 16
    icon.height: 16
    icon.color: control.palette.windowText

    readonly property bool lit: control.highlighted && control.enabled

    contentItem: Item {
        implicitWidth: label.implicitWidth + (shortcutText.text ? shortcutText.implicitWidth + 32 : 0)
                       + (control.checkable ? Look.indicatorSize + control.spacing : 0)
                       + (control.subMenu ? 16 : 0)
        implicitHeight: Math.max(label.implicitHeight, Look.breeze ? 20 : 18)
        IconLabel {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            x: control.checkable ? Look.indicatorSize + control.spacing : 0
            width: parent.width - x - (shortcutText.text ? shortcutText.implicitWidth + 24 : 0)
                   - (control.subMenu ? 16 : 0)
            alignment: Qt.AlignLeft
            mirrored: control.mirrored
            display: control.display
            icon: control.icon
            text: control.text
            font: control.font
            color: Look.breeze && control.lit ? control.palette.highlightedText : control.palette.windowText
            opacity: control.enabled ? 1 : 0.5
        }
        Text {
            id: shortcutText
            anchors { right: parent.right; rightMargin: control.subMenu ? 16 : 0
                      verticalCenter: parent.verticalCenter }
            textFormat: Text.PlainText
            text: control.action && control.action.shortcut
                  ? (typeof control.action.shortcut === "string"
                     ? control.action.shortcut : control.action.shortcut.toString())
                  : ""
            font: control.font
            color: Look.breeze && control.lit ? control.palette.highlightedText : control.palette.windowText
            opacity: 0.55
        }
    }

    indicator: CheckIndicator {
        control: control
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        visible: control.checkable
    }

    arrow: Shape {
        x: control.width - width - control.rightPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        width: 6
        height: 10
        visible: control.subMenu
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: control.palette.windowText
            strokeWidth: 1.4
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathSvg { path: "M 1 1 L 5 5 L 1 9" }
        }
    }

    background: Rectangle {
        implicitWidth: 180
        implicitHeight: Look.breeze ? 28 : 30
        radius: Look.itemRadius
        color: !control.lit ? "transparent"
             : Look.breeze ? control.palette.highlight
             : Look.alpha(control.palette.windowText, control.down ? 0.16 : 0.08)
    }
}
