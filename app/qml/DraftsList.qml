// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G47, G48, G57 — the posts not yet out: drafts (and what waits in the
// outbox) and scheduled posts. Used by File → Drafts… and by the own
// profile's Drafts tab.
ColumnLayout {
    id: root
    /// "drafts" or "scheduled".
    property string section: "drafts"
    signal opened()
    spacing: Theme.s2

    Component.onCompleted: composer.refreshScheduled()

    TabBar {
        id: tabs
        Layout.fillWidth: true
        currentIndex: root.section === "scheduled" ? 1 : 0
        onCurrentIndexChanged: root.section = currentIndex === 1 ? "scheduled" : "drafts"
        TabButton { text: qsTr("Drafts") }
        TabButton { text: qsTr("Scheduled posts") }
    }

    Text {
        Layout.fillWidth: true
        visible: root.section === "drafts" && composer.outboxCount > 0
        text: qsTr("%n post(s) will be sent when you're back online.", "", composer.outboxCount)
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }

    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 160
        clip: true
        spacing: 2
        model: root.section === "drafts" ? composer.drafts : composer.scheduledPosts
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
            id: entry
            required property var modelData
            width: ListView.view.width
            implicitHeight: entryRow.implicitHeight + Theme.s2 * 2
            radius: Theme.controlRadius
            color: entryHover.hovered ? Theme.controlFill : "transparent"
            HoverHandler { id: entryHover }

            RowLayout {
                id: entryRow
                anchors { fill: parent; margins: Theme.s2 }
                spacing: Theme.s2
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: root.section === "drafts" ? entry.modelData.excerpt : entry.modelData.text
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        color: entry.modelData.queued ? Theme.accent : Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                        text: root.section === "scheduled"
                              ? qsTr("Goes out %1").arg(entry.modelData.whenText)
                              : entry.modelData.queued ? qsTr("Waiting to be sent")
                              : [entry.modelData.replyTo ? qsTr("Reply to %1").arg(entry.modelData.replyTo) : "",
                                 entry.modelData.parts > 1 ? qsTr("Thread of %n", "", entry.modelData.parts) : "",
                                 entry.modelData.updatedText]
                                .filter((t) => t.length > 0).join(" · ")
                    }
                }
                Button {
                    visible: root.section === "drafts"
                    text: qsTr("Open")
                    flat: true
                    onClicked: { composer.openDraft(entry.modelData.id); root.opened() }
                }
                Button {
                    visible: root.section === "scheduled"
                    text: qsTr("Change time")
                    flat: true
                    onClicked: { reschedule.target = entry.modelData.id
                                 reschedule.picker.value = entry.modelData.when
                                 reschedule.open() }
                }
                Button {
                    visible: root.section === "scheduled"
                    text: qsTr("Post now")
                    flat: true
                    onClicked: composer.postScheduledNow(entry.modelData.id)
                }
                ToolButton {
                    text: "✕"
                    contentItem: Icon { name: "trash"; fallback: "✕"; size: 16; color: Theme.label }
                    Accessible.name: root.section === "drafts" ? qsTr("Delete draft")
                                                               : qsTr("Cancel this scheduled post")
                    ToolTip.text: Accessible.name
                    ToolTip.visible: hovered
                    onClicked: root.section === "drafts" ? composer.deleteDraft(entry.modelData.id)
                                                         : composer.cancelScheduled(entry.modelData.id)
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: parent.count === 0
            text: root.section === "drafts" ? qsTr("No drafts.")
                : composer.scheduledLoading ? qsTr("Loading…") : qsTr("Nothing is scheduled.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.footnote
        }
    }

    Dialog {
        id: reschedule
        property string target: ""
        property alias picker: reschedulePicker
        parent: Overlay.overlay
        x: (parent ? parent.width - width : 0) / 2
        y: (parent ? parent.height - height : 0) / 2
        modal: true
        title: qsTr("Change time")
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: composer.rescheduleScheduled(reschedule.target, reschedulePicker.value)
        DateTimePicker { id: reschedulePicker }
    }
}
