// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G44 — a post that announces an event: what, when, where, its state
// (cancelled, tentative, happening now), and the ways to take part or keep
// it — the calendar app (.ics), Nextcloud Calendar, the event page.
Rectangle {
    id: root
    required property var event
    required property string statusId
    required property string statusUrl
    required property var app

    readonly property bool cancelled: root.event.status === "cancelled"
    implicitHeight: column.implicitHeight + Theme.s3 * 2
    radius: Theme.radius
    color: Theme.surfaceRaised
    border.width: 1
    border.color: Theme.separator
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Event: %1, %2").arg(root.event.name).arg(root.event.when)

    component Action: Text {
        id: action
        signal activated()
        color: Theme.accent
        font.pointSize: Theme.footnote
        font.underline: actionHover.hovered
        Accessible.role: Accessible.Link
        Accessible.name: action.text
        Accessible.onPressAction: action.activated()
        HoverHandler { id: actionHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: action.activated() }
    }

    RowLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s3 }
        spacing: Theme.s3

        Icon { Layout.alignment: Qt.AlignTop; name: "calendar"; fallback: "📅"; size: 20
               color: root.cancelled ? Theme.tertiaryLabel : Theme.accent }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    text: root.event.name || qsTr("Event")
                    color: Theme.label
                    font.pointSize: Theme.body
                    font.weight: Font.DemiBold
                    font.strikeout: root.cancelled
                    wrapMode: Text.Wrap
                }
                Rectangle {
                    readonly property string label: root.cancelled ? qsTr("Cancelled")
                                                   : root.event.happeningNow ? qsTr("Happening now")
                                                   : root.event.status === "tentative" ? qsTr("Tentative")
                                                   : root.event.over ? qsTr("Over") : ""
                    visible: label.length > 0
                    implicitWidth: badge.implicitWidth + Theme.s2 * 2
                    implicitHeight: badge.implicitHeight + 4
                    radius: height / 2
                    color: root.cancelled ? Qt.rgba(Theme.destructive.r, Theme.destructive.g, Theme.destructive.b, 0.12)
                                          : Theme.accentMuted
                    Text {
                        id: badge
                        anchors.centerIn: parent
                        text: parent.label
                        color: root.cancelled ? Theme.destructive : Theme.accent
                        font.pointSize: Theme.caption
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: root.event.when
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: root.event.location || ""
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: Theme.s1
                spacing: Theme.s3
                visible: !root.cancelled && !root.event.over
                Action {
                    visible: (root.event.participationUrl || "").length > 0
                    text: qsTr("Take part")
                    onActivated: root.app.openContentLink(root.event.participationUrl)
                }
                Action {
                    text: qsTr("Add to calendar")
                    onActivated: {
                        const file = root.app.eventCalendarFile(root.statusId)
                        if (file.toString().length > 0) Qt.openUrlExternally(file)
                    }
                }
                Action {
                    visible: root.app.isNextcloud() && root.app.signedIn
                    text: qsTr("Add to Nextcloud Calendar")
                    onActivated: {
                        const call = root.app.api("POST", "api/v1/statuses/" + root.statusId + "/calendar/import")
                        call.finished.connect((ok) => root.app.toast(ok ? qsTr("Added to your calendar")
                                                                        : qsTr("This post has no event to add")))
                    }
                }
                Action {
                    visible: root.statusUrl.length > 0
                    text: qsTr("Event page")
                    onActivated: root.app.openContentLink(root.statusUrl)
                }
            }
        }
    }
}
