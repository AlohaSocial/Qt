// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G18 — Nextcloud Social's memories, above My Feed: what you posted on this
// day in earlier years, and how the week went for those who asked to be
// told. Hidden when there is nothing, or when the server has no memories.
Rectangle {
    id: root
    property int onThisDay: 0
    /// {enabled, this_week, last_week}; nothing is counted while it is off.
    property var recap: ({})
    property bool dismissed: false
    /// Whether there is anything to show. Kept apart from `visible`, which
    /// the place that shows the banner sets as it needs (and so replaces a
    /// binding written here).
    readonly property bool wanted: !root.dismissed && session.pages.available
                                   && (root.onThisDay > 0 || !!root.recap.enabled)
    visible: root.wanted
    implicitHeight: root.wanted ? row.implicitHeight + Theme.s3 * 2 : 0
    color: Theme.accentMuted

    function load() {
        root.onThisDay = 0
        root.recap = {}
        if (!session.pages.available) return
        session.pages.onThisDay().finished.connect((ok, data) => root.onThisDay = ok ? data.length : 0)
        session.pages.recap().finished.connect((ok, data) => root.recap = ok ? data : {})
    }
    Component.onCompleted: root.load()
    Connections {
        target: session.pages
        function onAccountChanged() { root.dismissed = false; root.load() }
    }

    RowLayout {
        id: row
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s2
        Icon { Layout.alignment: Qt.AlignTop; name: "calendar"; fallback: "▦"; size: 18; color: Theme.accent }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: !!root.recap.enabled
                text: visible ? recapText.headline + " " + recapText.compared : ""
                color: Theme.label
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                visible: root.onThisDay > 0
                text: qsTr("On this day: %n post(s) from earlier years", "", root.onThisDay)
                color: Theme.label
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
        WeeklyRecap { id: recapText; recap: root.recap }
        Button {
            visible: root.onThisDay > 0
            text: qsTr("Look back")
            flat: true
            onClicked: session.pages.open("memories")
        }
        ToolButton {
            text: qsTr("Hide")
            contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.label }
            Accessible.name: qsTr("Hide until tomorrow")
            onClicked: root.dismissed = true
        }
    }
}
