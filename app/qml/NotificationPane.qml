// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §7 — groups render as one row with a stacked avatar; filter chips across
// the top, backed by types/exclude_types on the wire. G68 — older pages load
// as the list scrolls; "Mark all as read" and "Refresh" sit beside the chips.
// G15 — rows newer than the read marker are drawn as new, with "You're
// caught up" under the last of them. G67 — day sections, the person behind
// each row, everyone in a group, Mute conversation; G64 — follow requests at
// the top. The row itself is NotificationRow, which the tray popover draws too.
ColumnLayout {
    id: root
    spacing: 0
    signal openStatus(string id)
    /// A warning, lost follows, a report or the year in review.
    signal openEvent(string kind, var event)
    readonly property var app: session
    readonly property var notes: notificationModel

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Math.max(chips.implicitHeight, actions.implicitHeight) + Theme.s2 * 2
        color: Theme.background
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Theme.separator
        }
        // As Android: the two actions at the trailing edge, small and quiet.
        Row {
            id: actions
            anchors { right: parent.right; top: parent.top; margins: Theme.s2
                      rightMargin: Theme.s3 }
            spacing: Theme.s1
            ToolButton {
                // A filtered list has not shown everything, so it cannot
                // mark everything read.
                visible: root.notes.filter === "All" && list.count > 0
                text: qsTr("Mark all as read")
                font.pointSize: Theme.caption
                implicitHeight: 22
                onClicked: root.app.markNotificationsRead()
            }
            ToolButton {
                text: qsTr("Refresh")
                font.pointSize: Theme.caption
                implicitHeight: 22
                onClicked: root.app.refreshNotifications()
            }
        }
        Flow {
            id: chips
            anchors { left: parent.left; top: parent.top; right: actions.left
                      margins: Theme.s2; leftMargin: Theme.s3 }
            spacing: Theme.s1
            // The keys are the model's filter names; the labels are shown.
            readonly property var labels: ({
                "All": qsTr("All"), "Mentions": qsTr("Mentions"), "Boosts": qsTr("Boosts"),
                "Favourites": qsTr("Favourites"), "Follows": qsTr("Follows"),
                "Polls": qsTr("Polls"), "Edits": qsTr("Edits") })
            Repeater {
                model: ["All", "Mentions", "Boosts", "Favourites", "Follows",
                        "Polls", "Edits"]
                delegate: Rectangle {
                    id: chip
                    required property string modelData
                    height: 22
                    width: chipText.implicitWidth + Theme.s3
                    radius: 11
                    color: root.notes.filter === chip.modelData
                           ? Theme.accentMuted
                           : (chipHover.hovered ? Theme.surfaceRaised : "transparent")
                    border.width: root.notes.filter === chip.modelData ? 0 : 1
                    border.color: Theme.separator
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: chips.labels[chip.modelData]
                        color: root.notes.filter === chip.modelData
                               ? Theme.accent : Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                    HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: chipText.text
                    KeyboardPress {
                        id: press
                        onPressed: {
                            root.notes.filter = chip.modelData
                            root.app.refreshNotifications()
                        }
                    }
                    TapHandler {
                        onTapped: press.pressed()
                    }
                }
            }
        }
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.notes
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        /// The top is in view: rows arriving above are shown, not slid in
        /// over the reader's head (finding 14; the same rule as My Feed).
        readonly property bool atTop: list.contentY <= list.originY + 4
        property bool wasAtTop: true
        onCountChanged: if (list.wasAtTop) list.positionViewAtBeginning()

        // G68 — the next page, ten rows before the end.
        onContentYChanged: {
            list.wasAtTop = list.atTop
            if (count > 0 && indexAt(contentX, contentY + height) >= count - 10) {
                root.app.loadOlderNotifications()
            }
        }

        // G64 — the requests wait at the top, on All and on Follows.
        header: Item {
            width: list.width
            readonly property bool requestsShown: (root.app.followRequestCount > 0
                                                   || root.app.followRequests.error.length > 0)
                                                  && (root.notes.filter === "All"
                                                      || root.notes.filter === "Follows")
            // G69 — what the notification policy held back, one row.
            readonly property bool filteredShown: root.app.notificationPolicy.pendingCount > 0
                                                  && root.notes.filter === "All"
            readonly property bool shown: requestsShown || filteredShown
            height: (filteredShown ? filteredRow.height : 0)
                    + (requestsShown ? requests.implicitHeight : 0)
            visible: shown
            // Growing moves the view's origin, which can read as having
            // scrolled away; a reader still at the first row is at the top.
            onHeightChanged: {
                if (list.wasAtTop || list.indexAt(list.contentX, list.contentY + 1) <= 0) {
                    list.positionViewAtBeginning()
                }
            }
            Rectangle {
                id: filteredRow
                visible: parent.filteredShown
                width: parent.width
                height: 44
                color: filteredHover.hovered ? Theme.controlFill : "transparent"
                HoverHandler { id: filteredHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: filteredDialog.openList() }
                KeyboardPress { onPressed: filteredDialog.openList() }
                Accessible.role: Accessible.Button
                Accessible.name: filteredText.text
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    spacing: Theme.s2
                    Icon { name: "filter"; fallback: "⧩"; size: 16; color: Theme.secondaryLabel }
                    Text {
                        id: filteredText
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("Filtered notifications (%1)").arg(root.app.notificationPolicy.pendingCount)
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    Icon { name: "forward"; fallback: "›"; size: 14; color: Theme.tertiaryLabel }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }
            FollowRequestsSection {
                id: requests
                visible: parent.requestsShown
                y: parent.filteredShown ? filteredRow.height : 0
                width: parent.width
                app: root.app
            }
        }

        footer: Item {
            width: list.width
            height: root.app.notificationsLoading ? 36 : 0
            visible: root.app.notificationsLoading
            Text {
                anchors.centerIn: parent
                text: qsTr("Loading older activities")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
        }

        // G67 — the web app's day sections: Today, This week, Earlier.
        section.property: "day"
        section.delegate: Item {
            id: dayHeader
            required property string section
            width: list.width
            implicitHeight: dayText.implicitHeight + Theme.s2 * 2
            Text {
                id: dayText
                anchors { left: parent.left; verticalCenter: parent.verticalCenter
                          leftMargin: Theme.s4 }
                textFormat: Text.PlainText
                text: dayHeader.section
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: dayHeader.section
            }
        }

        delegate: NotificationRow {
            width: list.width
            onOpenStatus: (id) => root.openStatus(id)
            onOpenProfile: (id) => root.app.openProfile(id)
            onOpenGroup: (key) => root.app.openGroupAccounts(key)
            onMuteToggled: (id) => root.app.toggleMuteConversation(id)
            onOpenEvent: (kind, event) => root.openEvent(kind, event)
            onRequestAnswered: (id, accept) => accept ? root.app.acceptFollowRequest(id)
                                                      : root.app.rejectFollowRequest(id)
        }

        // 05 §11 — designed, not a spinner.
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Theme.s6
            visible: list.count === 0 && root.app.followRequestCount === 0
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: root.app.signedIn ? qsTr("Nothing here yet")
                                       : qsTr("Sign in to see your activities")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
        }
    }

    // G69 — each account the policy held back, to let through or dismiss.
    Dialog {
        id: filteredDialog
        anchors.centerIn: parent
        width: Math.min(root.width - 24, 460)
        height: Math.min(root.height - 40, 480)
        modal: true
        title: qsTr("Filtered notifications")
        standardButtons: Dialog.Close
        function openList() {
            root.app.notificationPolicy.loadRequests()
            filteredDialog.open()
        }
        contentItem: ListView {
            clip: true
            spacing: Theme.s1
            model: root.app.notificationPolicy.requests
            delegate: RowLayout {
                id: request
                required property var modelData
                width: ListView.view.width
                spacing: Theme.s2
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: request.modelData.name + "  " + request.modelData.handle
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("%n notification(s)", "", request.modelData.count)
                              + (request.modelData.excerpt ? " · " + request.modelData.excerpt : "")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
                Button {
                    text: qsTr("Accept")
                    flat: true
                    onClicked: root.app.notificationPolicy.accept(request.modelData.id)
                }
                Button {
                    text: qsTr("Dismiss")
                    flat: true
                    onClicked: root.app.notificationPolicy.dismiss(request.modelData.id)
                }
            }
            Text {
                anchors.centerIn: parent
                visible: parent.count === 0
                textFormat: Text.PlainText
                text: root.app.notificationPolicy.loading ? qsTr("Loading…") : qsTr("Nothing is held back.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
            }
        }
    }
}
