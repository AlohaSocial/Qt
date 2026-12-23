// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Who is in one of the person's own pictures: handles, from any server. The
// server takes the whole list each time, so a name left out is taken off.
ServerPageWindow {
    id: root
    title: qsTr("Tag people")
    width: 460
    height: 340
    /// {status, people: [the accounts named already]}
    property var about: ({})
    property var missing: []

    onLoadRequested: {
        root.missing = []
        field.text = (root.about.people || []).map((p) => p.acct).join(", ")
        field.forceActiveFocus()
    }
    function wanted() {
        return field.text.split(/[,\s]+/).map((h) => h.replace(/^@/, "")).filter((h) => h.length > 0)
    }
    function save() {
        const asked = root.wanted()
        root.ask(session.pages.tagPeople(root.about.status, asked), (people) => {
            // A handle the server cannot find is left out without a word;
            // the word is said here.
            const found = people.map((p) => p.acct.toLowerCase())
            root.missing = asked.filter((h) => !found.some((f) => f === h.toLowerCase()
                                                            || f === h.toLowerCase().split("@")[0]))
            if (root.missing.length === 0) root.close()
        })
    }

    PageHeading { text: qsTr("Who is in this photo?") }
    TextField {
        id: field
        Layout.fillWidth: true
        enabled: root.pending === 0
        placeholderText: qsTr("alice@cloud.example, bob")
        Accessible.name: qsTr("People in this photo")
        onAccepted: root.save()
    }
    SettingsHint {
        text: qsTr("Handles, separated by commas — for example alice@cloud.example. Everyone named is told, and the photo appears under Tagged on their profile.")
    }
    Text {
        Layout.fillWidth: true
        visible: root.missing.length > 0
        text: qsTr("Your server couldn't find %1. The others are saved.").arg(root.missing.join(", "))
        textFormat: Text.PlainText
        color: Theme.destructive
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        spacing: Theme.s2
        Button { text: qsTr("Cancel"); flat: true; onClicked: root.close() }
        Button {
            text: qsTr("Save")
            highlighted: true
            enabled: root.pending === 0
            onClicked: root.save()
        }
    }
}
