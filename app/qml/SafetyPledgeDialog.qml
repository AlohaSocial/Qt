// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G95, 11 §1 — "Before you start": what Aloha Social stands for, read once
// before the first sign-in or the first look around a server. The words are
// the Apple app's, in British spelling. Not a store requirement on a
// desktop, but the same promise in every client.
Dialog {
    id: root

    /// session.pledge.
    property var pledge: null
    /// Agreed: whatever was waiting on it goes ahead.
    signal agreed()

    modal: true
    padding: Theme.s5
    width: Math.min(520, parent ? parent.width - Theme.s6 : 520)
    closePolicy: Popup.CloseOnEscape

    component Rule: RowLayout {
        id: rule
        property string glyph: ""
        property string icon: ""
        property string title: ""
        property string body: ""
        Layout.fillWidth: true
        spacing: Theme.s3
        Icon {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 22
            name: rule.icon
            fallback: rule.glyph
            color: Theme.accent
            size: 20
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: rule.title
                color: Theme.label
                font.pointSize: Theme.footnote
                font.bold: true
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: rule.body
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: Theme.s3

        Text {
            Layout.fillWidth: true
            text: qsTr("Before you start")
            color: Theme.label
            font.pointSize: Theme.title3
            font.bold: true
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Aloha Social shows posts from servers across the fediverse. Those "
                       + "servers are run by other people, and this app does not control "
                       + "what they publish.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }

        Rule {
            Layout.topMargin: Theme.s2
            icon: "block"
            glyph: "⊘"
            title: qsTr("No abuse, ever")
            body: qsTr("There is zero tolerance for objectionable content and abusive "
                       + "behaviour.")
        }
        Rule {
            icon: "report"
            glyph: "⚑"
            title: qsTr("You are in control")
            body: qsTr("Report any post or account, and block or mute anyone, from "
                       + "anywhere in the app.")
        }
        Rule {
            icon: "check"
            glyph: "✓"
            title: qsTr("Moderators, not magic")
            body: qsTr("Reports go to your server's moderators, and optionally to the "
                       + "poster's server too.")
        }
        Rule {
            icon: "close"
            glyph: "✕"
            title: qsTr("Gone means gone")
            body: qsTr("Accounts that abuse other people are removed from your view as "
                       + "soon as you block them.")
        }

        Text {
            Layout.fillWidth: true
            Layout.topMargin: Theme.s2
            text: qsTr("By continuing you agree to use Aloha Social without posting or "
                       + "promoting objectionable content, and to accept that other "
                       + "people's servers set their own rules.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.s2
            spacing: Theme.s2
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Not now")
                flat: true
                onClicked: root.close()
            }
            Button {
                id: agree
                text: qsTr("Agree and continue")
                highlighted: true
                onClicked: {
                    if (root.pledge) root.pledge.accept()
                    root.close()
                    root.agreed()
                }
            }
        }
    }
    onOpened: agree.forceActiveFocus()
}
