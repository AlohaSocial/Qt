// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One measure over time: thin bars on a baseline, the highest and the last
// one named, every other value on hover, and all of them as a sentence for a
// screen reader. One series, one colour; two measures are two charts.
ColumnLayout {
    id: root
    property string title: ""
    /// [{label, name, value}]: under the axis, in full, and how much.
    property var points: []
    readonly property real peak: Math.max(1, ...root.points.map((p) => p.value))
    readonly property int highest: root.points.findIndex((p) => p.value === root.peak)

    Layout.fillWidth: true
    spacing: Theme.s1
    Accessible.role: Accessible.Chart
    Accessible.name: root.title
    Accessible.description: root.points.map((p) => p.name + ": " + root.count(p.value)).join(", ")

    function count(value) { return Number(value).toLocaleString(Qt.locale(), "f", 0) }

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: root.title.length > 0
        text: root.title
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
    }
    Item {
        id: plot
        Layout.fillWidth: true
        Layout.preferredHeight: 110
        readonly property real slot: width / Math.max(1, root.points.length)
        Repeater {
            model: root.points
            delegate: Item {
                id: bar
                required property var modelData
                required property int index
                x: (plot.LayoutMirroring.enabled ? root.points.length - 1 - bar.index : bar.index) * plot.slot
                width: plot.slot
                height: plot.height
                HoverHandler { id: over }
                ToolTip.visible: over.hovered
                ToolTip.text: Theme.plain(bar.modelData.name + ": " + root.count(bar.modelData.value))
                Rectangle {
                    id: fill
                    anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                    width: Math.max(2, Math.min(28, bar.width - 2))
                    // Room above the highest for its number.
                    height: bar.modelData.value > 0
                            ? Math.max(2, (plot.height - 18) * bar.modelData.value / root.peak) : 0
                    topLeftRadius: Math.min(4, height)
                    topRightRadius: Math.min(4, height)
                    color: over.hovered ? Qt.lighter(Theme.accent, 1.15) : Theme.accent
                }
                Text {
                    textFormat: Text.PlainText
                    anchors { bottom: fill.top; bottomMargin: 2; horizontalCenter: parent.horizontalCenter }
                    visible: bar.modelData.value > 0
                             && (bar.index === root.highest || bar.index === root.points.length - 1)
                    text: root.count(bar.modelData.value)
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.separator }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: root.points.length > 0
        Text {
            textFormat: Text.PlainText
            text: root.points.length > 0 ? root.points[0].label : ""
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
        Item { Layout.fillWidth: true }
        Text {
            textFormat: Text.PlainText
            text: root.points.length > 0 ? root.points[root.points.length - 1].label : ""
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
    }
}
