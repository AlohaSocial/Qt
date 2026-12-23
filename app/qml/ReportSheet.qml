// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 11 §2 — the report sheet. Three rules are encoded here rather than in prose:
//
//  - It confirms. A report cannot be withdrawn from this side, so the primary
//    button is the last step and says what it will do.
//  - Forwarding is offered only for a remote account, and is off by default:
//    it sends the report to a server the person has no relationship with.
//  - Blocking is offered alongside, because a person who is reporting usually
//    also wants to stop seeing the account — but it is a separate choice and
//    is never done silently as part of reporting.
Dialog {
    id: root

    readonly property var moderation: session.moderation

    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent ? parent.width - Theme.s5 * 2 : 460)
    modal: true
    closePolicy: Popup.CloseOnEscape
    visible: root.moderation.reportOpen
    title: qsTr("Report %1").arg(Theme.plain(root.moderation.reportHandle))

    onRejected: root.moderation.cancelReport()

    footer: DialogButtonBox {
        Button {
            text: qsTr("Cancel")
            flat: true
            onClicked: root.moderation.cancelReport()
        }
        Button {
            text: root.moderation.reportSending ? qsTr("Sending…")
                                                : qsTr("Send report")
            enabled: !root.moderation.reportSending
            highlighted: true
            // G93 — blocking or muting goes after the report, as its own
            // request; reporting by itself does neither.
            onClicked: root.moderation.submitReport()
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s3

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: qsTr("This goes to the moderators of %1. They will see the "
                       + "posts you select and anything you write here.")
                  .arg(session.serverName)
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        SettingsLabel { text: qsTr("Why are you reporting this?") }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.s1
            Repeater {
                model: [
                    { key: "spam",      label: qsTr("It's spam") },
                    { key: "legal",     label: qsTr("It's illegal") },
                    { key: "violation", label: qsTr("It breaks a server rule") },
                    { key: "other",     label: qsTr("Something else") }
                ]
                delegate: RadioButton {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    checked: root.moderation.reportCategory === modelData.key
                    onToggled: if (checked)
                        root.moderation.reportCategory = modelData.key
                }
            }
        }

        // Rule ids only mean anything under "violation", which is why the
        // list appears only there rather than being always visible and inert.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.s4
            spacing: Theme.s1
            visible: root.moderation.reportCategory === "violation"
                     && root.moderation.serverRules.length > 0

            Repeater {
                model: root.moderation.serverRules
                delegate: CheckBox {
                    required property var modelData
                    Layout.fillWidth: true
                    text: Theme.plain(modelData.text)
                    checked: root.moderation.selectedRuleIds.indexOf(modelData.id) >= 0
                    onToggled: root.moderation.toggleRule(modelData.id)
                }
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.s4
            visible: root.moderation.reportCategory === "violation"
                     && root.moderation.serverRules.length === 0
            text: qsTr("This server hasn't published its rules, so the report "
                       + "will just say a rule was broken.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        SettingsLabel { text: qsTr("Anything else the moderators should know?") }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 90
            TextArea {
                verticalAlignment: TextEdit.AlignTop
                id: commentField
                text: root.moderation.reportComment
                onTextChanged: root.moderation.reportComment = text
                wrapMode: TextArea.Wrap
                Accessible.name: qsTr("Anything else the moderators should know?")
                placeholderText: qsTr("Optional")
                color: Theme.label
                font.pointSize: Theme.footnote
                background: Rectangle {
                    radius: 6
                    color: Theme.surfaceRaised
                }
            }
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            textFormat: Text.PlainText
            text: qsTr("%1 / %2").arg(root.moderation.reportComment.length)
                                 .arg(root.moderation.reportCommentLimit)
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }

        SettingsSeparator {}

        CheckBox {
            Layout.fillWidth: true
            // Only for a remote account: forwarding to one's own instance is
            // meaningless and the checkbox confuses.
            visible: root.moderation.reportIsRemote
            text: qsTr("Also send this to their own server")
            checked: root.moderation.reportForward
            onToggled: root.moderation.reportForward = checked
        }
        Text {
            Layout.fillWidth: true
            visible: root.moderation.reportIsRemote
            text: qsTr("Their server's moderators are strangers to you. Leave "
                       + "this off if you would rather they didn't see it.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }

        CheckBox {
            Layout.fillWidth: true
            text: qsTr("Also block them")
            checked: root.moderation.reportAlsoBlock
            onToggled: root.moderation.reportAlsoBlock = checked
        }
        CheckBox {
            Layout.fillWidth: true
            text: qsTr("Also mute them")
            checked: root.moderation.reportAlsoMute
            onToggled: root.moderation.reportAlsoMute = checked
        }
    }
}
