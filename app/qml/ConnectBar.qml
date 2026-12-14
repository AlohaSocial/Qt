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

    /// The shell confirms before signing out.
    signal signOutRequested()

    readonly property var app: session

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
                enabled: !root.app.busy
                placeholderText: qsTr("Your server \u2014 e.g. mastodon.social")
                text: "mastodon.social"
                color: Theme.label
                selectByMouse: true
                onAccepted: root.app.connectToServer(text)
                background: Rectangle {
                    radius: 8
                    color: Theme.surface
                    border.color: field.activeFocus ? Theme.accent : Theme.separator
                    border.width: 1
                }
            }

            Button {
                text: root.app.connected ? qsTr("Refresh") : qsTr("Connect")
                // Nothing can be refreshed for an expired account until it
                // signs in again; the banner above says so.
                enabled: !root.app.busy && !root.app.sessionExpired
                onClicked: root.app.connected ? root.app.refresh()
                                             : root.app.connectToServer(field.text)
            }

            Button {
                // 03 §10 — the sign-in button says what will happen, because
                // a window losing focus to a browser is startling unannounced.
                text: root.app.signingIn ? qsTr("Waiting\u2026")
                                        : qsTr("Sign in\u2026")
                // An expired account signs in from the banner instead.
                visible: root.app.connected && !root.app.signedIn && !root.app.sessionExpired
                enabled: !root.app.signingIn
                onClicked: root.app.signIn()
            }

            Button {
                text: qsTr("Sign out")
                // An expired account can still be removed from this device.
                visible: root.app.signedIn || root.app.sessionExpired
                onClicked: root.signOutRequested()
            }

            Button {
                text: qsTr("Disconnect")
                visible: root.app.connected && !root.app.signedIn && !root.app.sessionExpired
                onClicked: root.app.disconnectFromServer()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            visible: root.app.statusText.length > 0

            BusyIndicator {
                running: root.app.busy
                visible: root.app.busy
                implicitWidth: 16
                implicitHeight: 16
            }
            Text {
                Layout.fillWidth: true
                text: root.app.statusText
                // State.Failed === 3
                color: root.app.state === 3 ? Theme.destructive : Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
            Text {
                visible: root.app.connected && root.app.apiBase.length > 0
                text: root.app.signedIn ? root.app.handle : root.app.apiBase
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideLeft
                Layout.maximumWidth: 320
            }
        }
    }
}
