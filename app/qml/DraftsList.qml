// SPDX-License-Identifier: GPL-3.0-or-later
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
        onCurrentIndexChanged: root.section = ["drafts", "scheduled", "held", "archived"][currentIndex]
        TabButton { text: qsTr("Drafts") }
        TabButton { text: qsTr("Scheduled posts") }
        // G57 — Nextcloud Social: posts held for a moderator, and archived ones.
        TabButton { text: qsTr("Waiting for review"); visible: session.isNextcloud(); width: visible ? implicitWidth : 0 }
        TabButton { text: qsTr("Archived"); visible: session.isNextcloud(); width: visible ? implicitWidth : 0 }
    }
    property var held: []
    property var archived: []
    function loadNextcloud() {
        if (!session.isNextcloud()) return
        const review = session.api("GET", "api/v1/review")
        review.finished.connect((ok, data) => { if (ok) root.held = (data !== null && typeof data === "object" && typeof data.length === "number") ? Array.from(data) : [] })
        const archive = session.api("GET", "api/pixelfed/v1/archive/list")
        archive.finished.connect((ok, data) => { if (ok) root.archived = (data !== null && typeof data === "object" && typeof data.length === "number") ? Array.from(data) : [] })
    }
    onSectionChanged: if (section === "held" || section === "archived") root.loadNextcloud()

    Text {
        Layout.fillWidth: true
        visible: root.section === "drafts" && composer.outboxCount > 0
        text: qsTr("%n post(s) will be sent when you're back online.", "", composer.outboxCount)
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }

    // G57 — held and archived posts: what they say, and the one action each.
    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 160
        visible: root.section === "held" || root.section === "archived"
        clip: true
        model: root.section === "held" ? root.held : root.section === "archived" ? root.archived : []
        delegate: RowLayout {
            required property var modelData
            width: ListView.view.width
            Text {
                Layout.fillWidth: true
                text: (modelData.content || modelData.text || "").replace(/<[^>]*>/g, "")
                color: Theme.label
                font.pointSize: Theme.footnote
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
            }
            Button {
                text: root.section === "held" ? qsTr("Withdraw") : qsTr("Put back on profile")
                flat: true
                onClicked: {
                    const call = root.section === "held"
                        ? session.api("DELETE", "api/v1/review/" + modelData.id)
                        : session.api("POST", "api/pixelfed/v1/archive/remove/" + modelData.id)
                    call.finished.connect(() => root.loadNextcloud())
                }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: parent.count === 0
            text: root.section === "held" ? qsTr("Nothing is waiting for review.") : qsTr("Nothing is archived.")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.footnote
        }
    }

    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 160
        visible: root.section === "drafts" || root.section === "scheduled"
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
                        textFormat: Text.PlainText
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
                    onClicked: confirm.ask("now", entry.modelData.id, entry.modelData.text)
                }
                ToolButton {
                    text: "✕"
                    contentItem: Icon { name: "trash"; fallback: "✕"; size: 16; color: Theme.label }
                    Accessible.name: root.section === "drafts" ? qsTr("Delete draft")
                                                               : qsTr("Cancel this scheduled post")
                    ToolTip.text: Accessible.name
                    ToolTip.visible: hovered
                    onClicked: root.section === "drafts"
                               ? confirm.ask("delete", entry.modelData.id, entry.modelData.excerpt)
                               : confirm.ask("cancel", entry.modelData.id, entry.modelData.text)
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

    // None of these can be taken back, so each is asked about once.
    Dialog {
        id: confirm
        property string action: ""
        property string target: ""
        property string excerpt: ""
        function ask(action, target, excerpt) {
            confirm.action = action
            confirm.target = target
            confirm.excerpt = excerpt
            confirm.open()
        }
        parent: Overlay.overlay
        x: (parent ? parent.width - width : 0) / 2
        y: (parent ? parent.height - height : 0) / 2
        width: 380
        modal: true
        title: confirm.action === "delete" ? qsTr("Delete this draft?")
             : confirm.action === "cancel" ? qsTr("Cancel this scheduled post?")
                                           : qsTr("Post it now?")
        contentItem: ColumnLayout {
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: confirm.excerpt
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: confirm.action !== "now"
                text: confirm.action === "delete" ? qsTr("It can't be brought back.")
                                                  : qsTr("It won't be posted, and its text is gone.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
        footer: DialogButtonBox {
            Button {
                text: confirm.action === "cancel" ? qsTr("Keep it") : qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: confirm.action === "delete" ? qsTr("Delete")
                    : confirm.action === "cancel" ? qsTr("Cancel post") : qsTr("Post now")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        onAccepted: {
            if (confirm.action === "delete") {
                composer.deleteDraft(confirm.target)
            } else if (confirm.action === "cancel") {
                composer.cancelScheduled(confirm.target)
            } else {
                composer.postScheduledNow(confirm.target)
            }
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
