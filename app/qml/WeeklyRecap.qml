// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The weekly recap in words: how much this week, and against the last one.
QtObject {
    /// {enabled, this_week, last_week}
    property var recap: ({})
    readonly property int now: recap.this_week || 0
    readonly property int before: recap.last_week || 0
    readonly property string headline: now === 0 ? qsTr("Nothing posted this week yet.")
                                                 : qsTr("%n post(s) this week.", "", now)
    readonly property string compared: now === 0 && before === 0 ? qsTr("Last week was quiet too.")
        : now > before ? qsTr("Up from %n post(s) last week.", "", before)
        : now < before ? qsTr("Down from %n post(s) last week.", "", before)
        : qsTr("The same as last week.")
}
