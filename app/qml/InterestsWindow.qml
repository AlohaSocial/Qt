// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What shapes For you: whether the server learns from reading, what it has
// learned so far, the languages it may show, and starting over. As the web
// app's Settings → Reading → For you.
ServerPageWindow {
    id: root
    title: qsTr("For you")
    width: 520
    property var data: null
    readonly property var prefs: root.data ? root.data.settings : ({})
    readonly property var languages: root.prefs.languages || []
    signal openTag(string name)

    onLoadRequested: root.ask(session.pages.interests(), (data) => root.adopt(data))

    /// Every change is answered with the whole state.
    function adopt(data) {
        root.data = data
        session.pages.forYou.adopt(data)
    }
    function saveLanguages(codes) {
        root.ask(session.pages.setInterestSettings({ languages: codes }), (data) => root.adopt(data))
    }
    function languageName(code) {
        const known = composer.languages.find((l) => l.code === code)
        return known ? known.name : code
    }

    SettingsHint {
        visible: !!root.data && !root.prefs.enabled
        text: qsTr("Your server's administrator has turned For you off.")
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.data && !!root.prefs.enabled
        spacing: Theme.s3

        PageHeading { text: qsTr("Learning") }
        ServerSwitch {
            text: qsTr("Learn from my reading")
            value: !!root.prefs.learning
            onTurned: (on) => put(session.pages.setInterestSettings({ learning: on }))
            onSaved: (data) => root.adopt(data)
        }
        ServerSwitch {
            text: qsTr("Pause learning")
            enabled: !!root.prefs.learning
            value: !!root.prefs.paused
            hint: !root.prefs.learning
                  ? qsTr("Nothing you read changes your interests. The feed keeps what it has.")
                  : root.prefs.paused || root.prefs.instancePaused
                  ? qsTr("Learning is paused for now; what the server knows stays as it is.")
                  : root.data && root.data.thin
                  ? qsTr("The server keeps track of which hashtags you spend time on. It has not seen much yet.")
                  : qsTr("The server keeps track of which hashtags you spend time on, and nothing else. It stays on your server.")
            onTurned: (on) => put(session.pages.setInterestSettings({ paused: on }))
            onSaved: (data) => root.adopt(data)
        }

        PageHeading { text: qsTr("Interests") }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s1
            Repeater {
                model: root.data ? root.data.interests : []
                delegate: Button {
                    id: interest
                    required property var modelData
                    text: Theme.plain("#" + interest.modelData.tag)
                    flat: true
                    // Two sizes: a cloud of five reads as noise.
                    font.pointSize: interest.strong ? Theme.body : Theme.footnote
                    font.bold: interest.strong
                    readonly property bool strong: interest.modelData.score * 2 >= root.data.interests[0].score
                    onClicked: root.openTag(interest.modelData.tag)
                }
            }
        }
        SettingsHint {
            text: root.data && root.data.interests.length === 0
                  ? qsTr("No interests yet.")
                  : qsTr("Learned from what you read. Bigger means the server is surer.")
        }

        PageHeading { text: qsTr("Languages") }
        Repeater {
            model: root.languages
            delegate: RowLayout {
                id: spoken
                required property string modelData
                Layout.fillWidth: true
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: root.languageName(spoken.modelData)
                    color: Theme.label
                    font.pointSize: Theme.footnote
                }
                Button {
                    text: qsTr("Remove")
                    Accessible.name: qsTr("Remove %1").arg(root.languageName(spoken.modelData))
                    flat: true
                    onClicked: root.saveLanguages(root.languages.filter((c) => c !== spoken.modelData))
                }
            }
        }
        ComboBox {
            id: more
            Layout.preferredWidth: 280
            model: composer.languages.filter((l) => root.languages.indexOf(l.code) < 0)
            textRole: "name"
            valueRole: "code"
            currentIndex: -1
            displayText: qsTr("Add language")
            Accessible.name: qsTr("Add language")
            onActivated: { root.saveLanguages(root.languages.concat([more.currentValue])); more.currentIndex = -1 }
        }
        SettingsHint {
            text: qsTr("Only posts in these languages reach the feed. Leave it empty for all of them.")
        }

        Button {
            Layout.topMargin: Theme.s3
            text: qsTr("Reset my interests")
            flat: true
            onClicked: confirm.open()
        }
    }

    Dialog {
        id: confirm
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 380
        modal: true
        title: qsTr("Reset your interests?")
        contentItem: Text {
            text: qsTr("Everything the server has learned goes, and the feed starts over.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Reset"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.ask(session.pages.resetInterests(), (data) => root.adopt(data))
    }
}
