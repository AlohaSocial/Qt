// SPDX-License-Identifier: GPL-3.0-or-later
// 08 §5, §8 — when notifications are shown: as they arrive, likes, boosts and
// follows bundled by the hour, or everything but mentions in a digest at up
// to four hours of the day.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root

    required property var prefs
    /// "00:00" to "23:00", as quiet hours are picked.
    required property var hours

    spacing: Theme.s2

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        Text {
            text: qsTr("Delivery")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
        }
        ComboBox {
            id: delivery
            Layout.preferredWidth: 200
            model: [qsTr("As they arrive"), qsTr("In a digest")]
            currentIndex: root.prefs.notificationDigest ? 1 : 0
            onActivated: (index) => root.prefs.notificationDigest = index === 1
            Accessible.name: qsTr("Delivery")
        }
        Item { Layout.fillWidth: true }
    }

    SettingsCheckBox {
        Layout.fillWidth: true
        visible: !root.prefs.notificationDigest
        text: qsTr("Bundle favorites, boosts and follows into one notification an hour")
        checked: root.prefs.hourlyBundles
        onToggled: root.prefs.hourlyBundles = checked
    }

    Flow {
        Layout.fillWidth: true
        visible: root.prefs.notificationDigest
        spacing: Theme.s2
        Repeater {
            model: root.prefs.digestHours.length
            delegate: ComboBox {
                required property int index
                width: 96
                model: root.hours
                currentIndex: root.prefs.digestHours[index] ?? 0
                onActivated: (hour) => root.prefs.setDigestHour(index, hour)
                Accessible.name: qsTr("Digest %1").arg(index + 1)
            }
        }
        Button {
            flat: true
            visible: root.prefs.digestHours.length < 4
            text: qsTr("Add digest time")
            font.pointSize: Theme.footnote
            onClicked: root.prefs.addDigestHour()
        }
        Button {
            flat: true
            visible: root.prefs.digestHours.length > 1
            text: qsTr("Remove last digest time")
            font.pointSize: Theme.footnote
            onClicked: root.prefs.removeLastDigestHour()
        }
    }

    SettingsHint {
        visible: root.prefs.notificationDigest
        text: qsTr("Notifications are grouped and shown at these hours. Mentions and "
                   + "direct messages always come through at once. Quiet hours override "
                   + "digest times.")
    }
}
