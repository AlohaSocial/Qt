// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl
import QtQuick.Shapes
import AlohaStyle

// libadwaita's drop-down (a button with a chevron, a popover list) or
// Breeze's combo box.
T.ComboBox {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    leftPadding: Look.horizontalPadding
    rightPadding: Look.horizontalPadding + 16 + 8

    delegate: MenuItem {
        required property var model
        required property int index
        width: ListView.view.width
        text: model[control.textRole]
        highlighted: control.highlightedIndex === index
        checkable: false
        font.weight: control.currentIndex === index ? Font.DemiBold : Font.Normal
    }

    indicator: Shape {
        x: control.width - width - Look.horizontalPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        width: 10
        height: 6
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: control.palette.buttonText
            strokeWidth: 1.5
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: "M 1 1 L 5 5 L 9 1" }
        }
    }

    contentItem: T.TextField {
        text: control.editable ? control.editText : control.displayText
        enabled: control.editable
        autoScroll: control.editable
        readOnly: control.down
        inputMethodHints: control.inputMethodHints
        validator: control.validator
        selectByMouse: control.selectTextByMouse
        font: control.font
        color: control.palette.buttonText
        verticalAlignment: Text.AlignVCenter
    }

    background: Rectangle {
        implicitWidth: 140
        implicitHeight: Look.controlHeight
        radius: Look.radius
        opacity: control.enabled ? 1 : 0.5
        color: Look.buttonFill(control)
        border.width: Look.breeze ? 1 : 0
        border.color: Look.frameColour(control)
        FocusRing { control: control }
    }

    popup: T.Popup {
        y: control.height + 2
        width: Math.max(control.width, 180)
        implicitHeight: Math.min(contentItem.implicitHeight + topPadding + bottomPadding, 360)
        padding: Look.breeze ? 4 : 6
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0
            T.ScrollIndicator.vertical: ScrollIndicator {}
        }
        background: PopupFrame { colors: control.palette }
    }
}
