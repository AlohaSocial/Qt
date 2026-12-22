// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Moving your account: a copy to take along, what comes in from elsewhere,
// and carrying the followers from an old account here or from here to a new
// one.
ServerPageWindow {
    id: root
    title: qsTr("Moving your account")
    width: 620
    height: 760
    onLoadRequested: { bring.reload(); here.reload(); aliases.reload(); away.reload(); people.reload() }
    Connections {
        target: session
        // The parts that were waiting for it.
        function onNextcloudLoginChanged() { if (root.visible) root.reload() }
    }

    PageHeading { text: qsTr("Take a copy") }
    YourData {}

    PageHeading { text: qsTr("Bring something here") }
    BringThingsHere { id: bring; automatic: false }

    PageHeading { text: qsTr("Move here from another account") }
    MovingHere { id: here; automatic: false; onQueued: { bring.refresh(); aliases.reload() } }

    PageHeading { text: qsTr("Aliases") }
    AccountAliases { id: aliases; automatic: false }

    PageHeading { text: qsTr("Move away from here") }
    MovingAway { id: away; automatic: false }

    PageHeading { text: qsTr("People you knew elsewhere") }
    PeopleElsewhere { id: people; automatic: false; onQueued: bring.refresh() }
}
