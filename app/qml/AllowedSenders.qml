// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings → Safety: whom the notification policy always lets through,
// because the person accepted them once, and the way to have them judged
// again.
ServerSection {
    id: root
    property var list: null

    onLoadRequested: root.ask(session.pages.allowedSenders(), (data) => root.list = data)
    onCleared: root.list = null

    SettingsLabel { text: qsTr("Always let through") }
    Repeater {
        model: root.list || []
        delegate: PersonLine {
            id: sender
            required property var modelData
            person: sender.modelData
            onClicked: session.openProfile(sender.modelData.id)
            Button {
                text: qsTr("Filter again")
                Accessible.name: qsTr("Filter %1 again").arg(sender.name)
                flat: true
                onClicked: root.ask(session.pages.stopAllowing(sender.modelData.id), () => root.reload())
            }
        }
    }
    SettingsHint {
        visible: root.list !== null
        text: (root.list && root.list.length === 0 ? qsTr("Nobody yet") + ". " : "")
              + qsTr("When you choose to see a filtered sender's activities, they are listed here, and their activities always reach you.")
    }
    Connections {
        target: session.notificationPolicy
        // Somebody was just let through under Activities.
        function onAccepted() { root.reload() }
    }
}
