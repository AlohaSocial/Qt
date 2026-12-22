// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What an activity about no post explains when it is opened: a moderator's
// warning, in their words and with the way to appeal it, or why some
// follows are gone. The words are the Apple app's.
Dialog {
    id: root

    property var app: null
    /// "warning" or "severed".
    property string kind: "warning"
    /// NotificationModel's `event`: {sentence, text, warningId, appeal}.
    property var details: ({})
    readonly property string appealUrl: root.kind === "warning" && root.app && !root.details.appeal
                                        ? root.app.appealUrl(root.details.warningId || "") : ""

    function show(kind, details) {
        root.kind = kind
        root.details = details || {}
        root.open()
    }

    modal: true
    title: root.kind === "warning" ? qsTr("Moderation warning") : qsTr("Lost connections")
    width: Math.min(420, parent ? parent.width - Theme.s6 : 420)
    closePolicy: Popup.CloseOnEscape
    standardButtons: Dialog.Close

    component Line: Text {
        Layout.fillWidth: true
        visible: text.length > 0
        textFormat: Text.PlainText
        color: Theme.label
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.s3
        Line {
            text: root.details.sentence || ""
            font.weight: Font.DemiBold
        }
        // The moderator's own words.
        Line { text: root.details.text || "" }
        Line {
            visible: root.kind === "severed"
            color: Theme.secondaryLabel
            text: qsTr("When a server or an account is blocked or suspended, the follows between you and them "
                       + "end. Following them again is not possible while the block lasts.")
        }
        Line {
            text: root.kind !== "warning" || !root.details.appeal ? ""
                : root.details.appeal === "approved" ? qsTr("Your appeal was approved.")
                : root.details.appeal === "rejected" ? qsTr("Your appeal was rejected.")
                : qsTr("Your appeal is waiting for a moderator.")
        }
        Line {
            visible: root.kind === "warning"
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            text: qsTr("This came from the moderators of your server.")
        }
        Button {
            visible: root.appealUrl.length > 0
            flat: true
            text: qsTr("Appeal this decision")
            ToolTip.text: qsTr("Opens your server's website.")
            ToolTip.visible: hovered
            onClicked: { root.app.openContentLink(root.appealUrl); root.close() }
        }
    }
}
