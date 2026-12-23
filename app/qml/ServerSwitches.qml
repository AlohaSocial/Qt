// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings → Nextcloud: the switches Nextcloud Social keeps on the server
// (G87). Each names the key it means.
ServerSection {
    id: root
    property bool hideAi: false
    property bool filesComments: false
    property string directMessages: ""
    property bool loaded: false

    onLoadRequested: {
        root.ask(session.pages.aiContent(), (data) => { root.hideAi = data.hide; root.loaded = true })
        root.ask(session.pages.filesComments(), (data) => root.filesComments = data.enabled)
        root.ask(session.pages.directMessages(), (data) => root.directMessages = data.from)
    }
    onCleared: { root.loaded = false; root.directMessages = "" }

    ServerSwitch {
        text: qsTr("Hide posts made with AI")
        hint: qsTr("Posts that say they were made with AI, by a hashtag or by their photos, are left out of every timeline.")
        enabled: root.loaded
        value: root.hideAi
        onTurned: (on) => put(session.pages.setHideAiContent(on))
        onSaved: (data) => root.hideAi = data.hide
    }
    ServerSwitch {
        text: qsTr("Show replies as comments in Files")
        hint: qsTr("A reply to a post you made from a file in your Nextcloud is added to that file as a comment as well.")
        enabled: root.loaded
        value: root.filesComments
        onTurned: (on) => put(session.pages.setFilesComments(on))
        onSaved: (data) => root.filesComments = data.enabled
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        Text {
            text: qsTr("Who can message you")
            color: Theme.label
            font.pointSize: Theme.footnote
        }
        ComboBox {
            id: who
            readonly property var keys: ["all", "following", "none"]
            model: [qsTr("Everybody"), qsTr("People you follow"), qsTr("Nobody")]
            enabled: root.directMessages.length > 0
            currentIndex: keys.indexOf(root.directMessages)
            Accessible.name: qsTr("Who can message you")
            onActivated: (index) => {
                const settle = () => who.currentIndex = Qt.binding(() => who.keys.indexOf(root.directMessages))
                root.ask(session.pages.setDirectMessages(who.keys[index]),
                         (data) => { root.directMessages = data.from; settle() },
                         (error) => { root.error = error; settle() })
            }
        }
    }
    SettingsHint {
        text: qsTr("A message from somebody not allowed never reaches you. Conversations you started stay open.")
    }
}
