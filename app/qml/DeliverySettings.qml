// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings → Nextcloud: when the server tells the person about their
// activities in Nextcloud's own notifications (G87) — as they arrive or in
// a digest, what comes through all the same, and the hours to stay quiet.
// Every change goes out by itself; the answer is what is shown.
ServerSection {
    id: root
    property var delivery: null
    readonly property bool digest: !!root.delivery && root.delivery.mode === "digest"
    readonly property bool quiet: !!root.delivery && root.delivery.quiet.from.length > 0
    readonly property int maxTimes: 4

    onLoadRequested: root.ask(session.pages.notificationDelivery(), (data) => root.delivery = data)
    onCleared: root.delivery = null

    function save(changes) {
        root.ask(session.pages.setNotificationDelivery(changes), (data) => root.delivery = data,
                 // Drawn again from what the server still has.
                 (error) => { root.error = error; root.delivery = Object.assign({}, root.delivery) })
    }
    /// The first full hour of the day not taken yet, after the last.
    function anotherTime() {
        const times = root.delivery.times
        let hour = (parseInt(times[times.length - 1]) + 2) % 24
        while (times.some((t) => parseInt(t) === hour)) hour = (hour + 1) % 24
        return String(hour).padStart(2, "0") + ":00"
    }

    component TimeField: TextField {
        id: field
        /// As the server has it, HH:MM.
        property string time: ""
        signal chosen(string time)
        implicitWidth: 76
        horizontalAlignment: TextInput.AlignHCenter
        placeholderText: "08:00"
        validator: RegularExpressionValidator { regularExpression: /^([01][0-9]|2[0-3]):[0-5][0-9]$/ }
        text: field.time
        onEditingFinished: if (field.text !== field.time) field.chosen(field.text)
        // Half a time is none: leaving the field brings the old one back.
        onActiveFocusChanged: if (!field.activeFocus && !field.acceptableInput) field.text = Qt.binding(() => field.time)
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.delivery !== null
        spacing: Theme.s1

        ButtonGroup { id: modes }
        RadioButton {
            text: qsTr("As they arrive")
            ButtonGroup.group: modes
            checked: !root.digest
            onClicked: root.save({ mode: "instant" })
        }
        RadioButton {
            text: qsTr("In a digest")
            ButtonGroup.group: modes
            checked: root.digest
            onClicked: root.save({ mode: "digest" })
        }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.s5
            visible: root.digest
            spacing: Theme.s2
            Repeater {
                model: root.digest ? root.delivery.times : []
                delegate: Row {
                    id: slot
                    required property string modelData
                    required property int index
                    spacing: 0
                    TimeField {
                        time: slot.modelData
                        Accessible.name: qsTr("Digest time %1").arg(slot.index + 1)
                        onChosen: (time) => {
                            const times = root.delivery.times.slice()
                            times[slot.index] = time
                            root.save({ times: times })
                        }
                    }
                    Button {
                        visible: root.delivery.times.length > 1
                        text: "×"
                        flat: true
                        implicitWidth: 28
                        Accessible.name: qsTr("Remove the digest at %1").arg(slot.modelData)
                        onClicked: root.save({ times: root.delivery.times.filter((t) => t !== slot.modelData) })
                    }
                }
            }
            Button {
                visible: root.digest && root.delivery.times.length < root.maxTimes
                text: qsTr("Add digest time")
                flat: true
                onClicked: root.save({ times: root.delivery.times.concat([root.anotherTime()]) })
            }
        }
        SettingsHint {
            visible: root.digest
            text: qsTr("Phone and desktop get one summary, grouped by kind.")
        }

        Text {
            Layout.topMargin: Theme.s2
            text: qsTr("Still at once")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
        }
        ServerSwitch {
            text: qsTr("Direct messages")
            value: !!root.delivery && root.delivery.passthrough.direct
            onTurned: (on) => put(session.pages.setNotificationDelivery({ passthrough: { direct: on } }))
            onSaved: (data) => root.delivery = data
        }
        ServerSwitch {
            text: qsTr("Mentions from people I follow")
            value: !!root.delivery && root.delivery.passthrough.mentions_from_followed
            onTurned: (on) => put(session.pages.setNotificationDelivery({ passthrough: { mentions_from_followed: on } }))
            onSaved: (data) => root.delivery = data
        }

        ServerSwitch {
            Layout.topMargin: Theme.s2
            text: qsTr("Quiet hours")
            value: root.quiet
            onTurned: (on) => put(session.pages.setNotificationDelivery({
                quiet: on ? { from: "22:00", to: "07:00" } : { from: "", to: "" } }))
            onSaved: (data) => root.delivery = data
        }
        RowLayout {
            Layout.leftMargin: Theme.s5
            visible: root.quiet
            spacing: Theme.s2
            Text { text: qsTr("From"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TimeField {
                time: root.quiet ? root.delivery.quiet.from : ""
                Accessible.name: qsTr("Quiet hours start")
                onChosen: (time) => root.save({ quiet: { from: time, to: root.delivery.quiet.to } })
            }
            Text { text: qsTr("Until"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            TimeField {
                time: root.quiet ? root.delivery.quiet.to : ""
                Accessible.name: qsTr("Quiet hours end")
                onChosen: (time) => root.save({ quiet: { from: root.delivery.quiet.from, to: time } })
            }
        }
        SettingsHint {
            visible: root.quiet
            text: qsTr("Nothing but the exceptions above between these times; a summary when they end.")
        }
    }
}
