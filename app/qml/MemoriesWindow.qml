// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What the person wrote on this day in earlier years, and the switch for the
// line about their week (G18).
ServerPageWindow {
    id: root
    title: qsTr("On this day")
    width: 520
    height: 560
    property var posts: null
    property var recap: null
    signal openPost(string id)
    /// The week is counted, or not any more: the line above My Feed follows.
    signal weekChanged()

    onLoadRequested: {
        root.ask(session.pages.onThisDay(), (data) => root.posts = data)
        root.ask(session.pages.recap(), (data) => root.recap = data)
    }

    PageHeading { text: qsTr("On this day") }
    SettingsHint {
        visible: root.posts !== null && root.posts.length === 0
        text: qsTr("Nothing from this day in earlier years.")
    }
    Repeater {
        model: root.posts || []
        delegate: PostLine {
            id: memory
            required property var modelData
            status: memory.modelData
            note: qsTr("%n year(s) ago", "", Math.max(1, new Date().getFullYear()
                                                         - new Date(memory.modelData.created_at).getFullYear()))
            onClicked: root.openPost(memory.modelData.id)
        }
    }

    PageHeading { text: qsTr("This week") }
    ServerSwitch {
        enabled: root.recap !== null
        text: qsTr("Weekly recap")
        value: !!root.recap && !!root.recap.enabled
        hint: qsTr("Once a week, a line at the top of your feed says how much you posted against the week before. Counted on your server, shown to you alone.")
        onTurned: (on) => put(session.pages.setRecap(on))
        // The answer says only that it is on; what was counted is asked for.
        onSaved: root.ask(session.pages.recap(), (data) => { root.recap = data; root.weekChanged() })
    }
    WeeklyRecap { id: words; recap: root.recap || ({}) }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: !!root.recap && !!root.recap.enabled
        text: visible ? words.headline + " " + words.compared : ""
        color: Theme.label
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
}
