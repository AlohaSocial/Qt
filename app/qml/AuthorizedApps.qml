// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings → Nextcloud: the apps signed in to the account (G88). Anyone
// signed in can see them; signing one out takes the Nextcloud login, as an
// app must not be able to lock the others out.
ServerSection {
    id: root
    property var list: []

    onLoadRequested: root.ask(session.pages.authorizedApps(), (data) => root.list = data)
    onCleared: root.list = []

    function day(seconds) { return new Date(seconds * 1000).toLocaleDateString(Qt.locale(), Locale.ShortFormat) }

    NextcloudNeeded {
        visible: root.list.length > 0 && !session.nextcloudLoginAvailable
        reason: qsTr("Signing an app out needs a connection to the Nextcloud your account lives on.")
    }
    Repeater {
        model: root.list
        delegate: RowLayout {
            id: app
            required property var modelData
            readonly property string name: app.modelData.name || qsTr("An app")
            Layout.fillWidth: true
            spacing: Theme.s2
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: app.name
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: {
                        const parts = []
                        if (app.modelData.created_at) parts.push(qsTr("Signed in %1").arg(root.day(app.modelData.created_at)))
                        if (app.modelData.last_used_at) parts.push(qsTr("Last used %1").arg(root.day(app.modelData.last_used_at)))
                        return parts.join(" · ")
                    }
                    visible: text.length > 0
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
            Button {
                visible: session.nextcloudLoginAvailable
                text: qsTr("Revoke access")
                Accessible.name: qsTr("Sign %1 out").arg(app.name)
                flat: true
                onClicked: { confirm.app = app.modelData; confirm.name = app.name; confirm.open() }
            }
        }
    }
    SettingsHint {
        visible: root.list.length === 0 && root.pending === 0 && root.error.length === 0
        text: qsTr("No other app is signed in to your account.")
    }

    Dialog {
        id: confirm
        property var app: ({})
        property string name: ""
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 380
        modal: true
        title: Theme.plain(qsTr("Sign %1 out?").arg(confirm.name))
        contentItem: Text {
            text: qsTr("This app will lose access to your account. You can authorize it again by signing in.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); flat: true; DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Revoke access"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: root.ask(session.pages.revokeApp(String(confirm.app.id)), () => root.reload())
    }
}
