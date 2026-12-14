// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G18 — Nextcloud Social's memories, above My Feed: what you posted on this
// day in earlier years, and the week in review. Hidden when there is
// nothing, or when the server has no memories.
Rectangle {
    id: root
    property int onThisDay: 0
    property bool recap: false
    property bool dismissed: false
    /// Whether there is anything to show. Kept apart from `visible`, which
    /// the place that shows the banner sets as it needs (and so replaces a
    /// binding written here).
    readonly property bool wanted: !root.dismissed && session.signedIn && session.isNextcloud()
                                   && (root.onThisDay > 0 || root.recap)
    visible: root.wanted
    implicitHeight: root.wanted ? row.implicitHeight + Theme.s3 * 2 : 0
    color: Theme.accentMuted

    function load() {
        if (!session.signedIn || !session.isNextcloud()) return
        const day = session.api("GET", "api/v1/memories/on_this_day")
        day.finished.connect((ok, data) => {
            root.onThisDay = ok ? ((data !== null && typeof data === "object" && typeof data.length === "number") ? data.length : (data.statuses || []).length) : 0
        })
        const week = session.api("GET", "api/v1/memories/recap")
        week.finished.connect((ok, data) => {
            root.recap = ok && data !== null && ((data !== null && typeof data === "object" && typeof data.length === "number") ? data.length > 0
                                                 : (data.enabled !== false && Object.keys(data).length > 0))
        })
    }
    Component.onCompleted: root.load()
    Connections { target: session; function onAccountSwitched() { root.dismissed = false; root.load() } }

    RowLayout {
        id: row
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s2
        Icon { name: "calendar"; fallback: "▦"; size: 18; color: Theme.accent }
        Text {
            Layout.fillWidth: true
            text: root.onThisDay > 0 ? qsTr("On this day: %n post(s) from earlier years", "", root.onThisDay)
                                     : qsTr("Your week in review is ready")
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        Button {
            visible: root.onThisDay > 0
            text: qsTr("Look back")
            flat: true
            onClicked: session.openFeed("api/v1/memories/on_this_day", qsTr("On this day"))
        }
        Button {
            visible: root.recap
            text: qsTr("Your week")
            flat: true
            onClicked: session.openFeed("api/v1/memories/recap", qsTr("Your week"))
        }
        ToolButton {
            text: qsTr("Hide")
            contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.label }
            Accessible.name: qsTr("Hide until tomorrow")
            onClicked: root.dismissed = true
        }
    }
}
