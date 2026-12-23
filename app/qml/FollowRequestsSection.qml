// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G64 — the people waiting to follow you, at the top of Activities while
// anyone is waiting and absent otherwise: where the web app keeps them, with
// its words ("2 people ask to follow you", Accept, Reject). An answer takes
// the person off the list at once; a refusal from the server puts them back
// and says so.
ColumnLayout {
    id: root

    required property var app
    readonly property var requests: root.app.followRequests

    spacing: 0
    visible: root.requests.count > 0 || root.requests.error.length > 0

    Text {
        Layout.fillWidth: true
        Layout.leftMargin: Theme.s4
        Layout.rightMargin: Theme.s4
        Layout.topMargin: Theme.s3
        Layout.bottomMargin: Theme.s1
        textFormat: Text.PlainText
        text: qsTr("%n people ask to follow you", "", root.requests.count)
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }

    Repeater {
        model: root.requests
        delegate: AccountRow {
            id: request
            Layout.fillWidth: true
            showFollowButton: false
            actionText: qsTr("Accept")
            secondaryActionText: qsTr("Reject")
            onOpenRequested: (id) => root.app.openProfile(id)
            onActionTriggered: root.app.acceptFollowRequest(request.accountId)
            onSecondaryActionTriggered: root.app.rejectFollowRequest(request.accountId)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Theme.s3
        visible: root.requests.error.length > 0
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            text: qsTr("Failed to load follow requests")
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
        Button {
            text: qsTr("Try again")
            flat: true
            font.pointSize: Theme.caption
            onClicked: root.app.refreshFollowRequests()
        }
    }

    Button {
        Layout.alignment: Qt.AlignHCenter
        Layout.margins: Theme.s2
        visible: root.requests.count > 0 && !root.requests.exhausted
                 && root.requests.error.length === 0
        flat: true
        font.pointSize: Theme.caption
        text: root.requests.loading ? qsTr("Loading…") : qsTr("Load more")
        enabled: !root.requests.loading
        onClicked: root.requests.loadMore()
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.separator
    }
}
