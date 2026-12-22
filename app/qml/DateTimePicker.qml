// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G48 — a free date and time: a month to pick the day from, and the hour
// and minute. The value is a local Date; the composer sends it as UTC.
ColumnLayout {
    id: root
    property date value: new Date(Date.now() + 60 * 60 * 1000)
    spacing: Theme.s2

    function setDay(day) {
        const d = new Date(root.value)
        d.setFullYear(day.getFullYear(), day.getMonth(), day.getDate())
        root.value = d
    }
    function setTime(h, m) {
        const d = new Date(root.value)
        d.setHours(h, m, 0, 0)
        root.value = d
    }

    RowLayout {
        Layout.fillWidth: true
        ToolButton {
            text: "‹"
            contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
            Accessible.name: qsTr("Previous month")
            onClicked: {
                if (grid.month === 0) {
                    grid.month = 11;
                    grid.year--;
                } else {
                    grid.month--;
                }
            }
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: grid.locale.standaloneMonthName(grid.month) + " " + grid.year
            color: Theme.label
            font.pointSize: Theme.body
            font.bold: true
        }
        ToolButton {
            text: "›"
            contentItem: Icon { name: "forward"; fallback: "›"; size: 16; color: Theme.label }
            Accessible.name: qsTr("Next month")
            onClicked: {
                if (grid.month === 11) {
                    grid.month = 0;
                    grid.year++;
                } else {
                    grid.month++;
                }
            }
        }
    }
    DayOfWeekRow {
        Layout.fillWidth: true
        locale: grid.locale
        delegate: Text {
            required property string shortName
            textFormat: Text.PlainText
            text: shortName
            horizontalAlignment: Text.AlignHCenter
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
    }
    MonthGrid {
        id: grid
        Layout.fillWidth: true
        month: root.value.getMonth()
        year: root.value.getFullYear()
        locale: Qt.locale()
        delegate: Rectangle {
            id: dayCell
            required property var model
            readonly property bool chosen: dayCell.model.day === root.value.getDate()
                                           && dayCell.model.month === root.value.getMonth()
                                           && dayCell.model.year === root.value.getFullYear()
            readonly property bool past: new Date(dayCell.model.year, dayCell.model.month,
                                                  dayCell.model.day, 23, 59) < new Date()
            implicitWidth: 34
            implicitHeight: 30
            radius: Theme.controlRadius
            color: dayCell.chosen ? Theme.accent : dayHover.hovered && !dayCell.past ? Theme.controlFill
                                                                                    : "transparent"
            opacity: dayCell.model.month === grid.month ? 1 : 0.35
            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: dayCell.model.day
                color: dayCell.chosen ? Theme.accentText : dayCell.past ? Theme.tertiaryLabel : Theme.label
                font.pointSize: Theme.footnote
                font.bold: dayCell.model.today
            }
            HoverHandler { id: dayHover }
            TapHandler {
                enabled: !dayCell.past
                onTapped: root.setDay(dayCell.model.date)
            }
            KeyboardPress { enabled: !dayCell.past; onPressed: root.setDay(dayCell.model.date) }
            Accessible.role: Accessible.Button
            Accessible.name: dayCell.model.date.toLocaleDateString(Qt.locale(), Locale.LongFormat)
        }
    }
    RowLayout {
        spacing: Theme.s2
        Text { text: qsTr("Time"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
        SpinBox {
            id: hours
            from: 0; to: 23
            value: root.value.getHours()
            editable: true
            onValueModified: root.setTime(hours.value, minutes.value)
            Accessible.name: qsTr("Hour")
        }
        Text { text: ":"; color: Theme.label }
        SpinBox {
            id: minutes
            from: 0; to: 59
            stepSize: 5
            value: root.value.getMinutes()
            editable: true
            textFromValue: (v) => (v < 10 ? "0" : "") + v
            onValueModified: root.setTime(hours.value, minutes.value)
            Accessible.name: qsTr("Minute")
        }
    }
}
