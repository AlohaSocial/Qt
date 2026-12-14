// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 03 §10 — the sign-in screen's three states, as a bar rather than a window
// until the OAuth flow lands. Probing names the candidate being tried, which
// is honest about what is happening and makes the 10-second budget feel
// intentional rather than slow.
Rectangle {
    id: root
    implicitHeight: content.implicitHeight + Theme.s3 * 2
    color: Theme.surfaceRaised

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    ColumnLayout {
        id: content
        anchors { fill: parent; margins: Theme.s3 }
        spacing: Theme.s2

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2

            TextField {
                id: field
                Layout.fillWidth: true
                enabled: !session.busy
                placeholderText: qsTr("Your server \u2014 e.g. mastodon.social")
                text: "mastodon.social"
                color: Theme.label
                selectByMouse: true
                onAccepted: session.connectToServer(text)
                background: Rectangle {
                    radius: 8
                    color: Theme.surface
                    border.color: field.activeFocus ? Theme.accent : Theme.separator
                    border.width: 1
                }
            }

            Button {
                text: session.connected ? qsTr("Refresh") : qsTr("Connect")
                enabled: !session.busy
                onClicked: session.connected ? session.refresh()
                                             : session.connectToServer(field.text)
            }

            Button {
                // 03 §10 — the sign-in button says what will happen, because
                // a window losing focus to a browser is startling unannounced.
                text: session.signingIn ? qsTr("Waiting\u2026")
                                        : qsTr("Sign in\u2026")
                visible: session.connected && !session.signedIn
                enabled: !session.signingIn
                onClicked: session.signIn()
            }

            Button {
                text: qsTr("Sign out")
                visible: session.signedIn
                onClicked: session.signOut()
            }

            Button {
                text: qsTr("Disconnect")
                visible: session.connected && !session.signedIn
                onClicked: session.disconnectFromServer()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            visible: session.statusText.length > 0

            BusyIndicator {
                running: session.busy
                visible: session.busy
                implicitWidth: 16
                implicitHeight: 16
            }
            Text {
                Layout.fillWidth: true
                text: session.statusText
                // State.Failed === 3
                color: session.state === 3 ? Theme.destructive : Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
            Text {
                visible: session.connected && session.apiBase.length > 0
                text: session.signedIn ? session.handle : session.apiBase
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideLeft
                Layout.maximumWidth: 320
            }
        }
    }
}
