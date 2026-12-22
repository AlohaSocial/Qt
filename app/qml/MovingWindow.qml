// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Moving your account: a copy to take along, and what comes in from
// elsewhere.
ServerPageWindow {
    id: root
    title: qsTr("Moving your account")
    width: 620
    height: 760
    onLoadRequested: bring.reload()

    PageHeading { text: qsTr("Take a copy") }
    YourData {}

    PageHeading { text: qsTr("Bring something here") }
    BringThingsHere { id: bring; automatic: false }
}
