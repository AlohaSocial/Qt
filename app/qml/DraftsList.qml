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
        readonly property var sections: ["drafts", "scheduled", "held", "archived"]
        currentIndex: Math.max(0, sections.indexOf(root.section))
        onCurrentIndexChanged: root.section = sections[currentIndex]
        TabButton { text: qsTr("Drafts") }
        TabButton { text: qsTr("Scheduled posts") }
        // G57 — Nextcloud Social: posts held for a moderator, and archived ones.
        TabButton { text: qsTr("Waiting for review"); visible: session.isNextcloud(); width: visible ? implicitWidth : 0 }
        TabButton { text: qsTr("Archived"); visible: session.isNextcloud(); width: visible ? implicitWidth : 0 }
    }
    property var held: []
    property var archived: []
    /// Why the list of one of the two is not there.
    property string error: ""
    readonly property bool reviewing: root.section === "held"
    function loadNextcloud() {
        root.error = ""
        // Not `reviewing`: as this runs on the section's change, it may still
        // say what was true before.
        if (root.section === "held" && session.nextcloudLoginAvailable) {
            session.pages.heldPosts().finished.connect((ok, data, error) => {
                root.held = ok ? data : []
                if (!ok) root.error = error
            })
        } else if (root.section === "archived") {
            session.api("GET", "api/pixelfed/v1/archive/list").finished.connect((ok, data, error) => {
                root.archived = ok ? data : []
                if (!ok) root.error = error
            })
        }
    }
    function putBack(id) {
        const call = root.reviewing ? session.pages.withdrawHeldPost(id)
                                    : session.api("POST", "api/pixelfed/v1/archive/remove/" + id)
        call.finished.connect((ok, data, error) => { if (ok) root.loadNextcloud(); else root.error = error })
    }
    onSectionChanged: root.loadNextcloud()
    Connections {
        target: session
        function onNextcloudLoginChanged() { if (root.reviewing) root.loadNextcloud() }
    }
    Connections {
        target: session.pages
        function onAccountChanged() { root.held = []; root.archived = []; root.loadNextcloud() }
    }

    NextcloudNeeded {
        visible: root.reviewing && !session.nextcloudLoginAvailable
        reason: qsTr("Posts waiting for a moderator are shown to your Nextcloud login only.")
    }
    Text {
        Layout.fillWidth: true
        visible: root.reviewing && root.held.length > 0
        text: qsTr("When a moderator has to look at a post before it goes out, it waits here until they do.")
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        visible: root.error.length > 0 && (root.reviewing || root.section === "archived")
        text: root.error
        textFormat: Text.PlainText
        color: Theme.destructive
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }

    Text {
        Layout.fillWidth: true
        visible: root.section === "drafts" && composer.outboxCount > 0
        textFormat: Text.PlainText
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
            id: waiting
            required property var modelData
            width: ListView.view.width
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    // A held post is what was typed; an archived one is HTML.
                    text: root.reviewing ? waiting.modelData.spoiler_text || waiting.modelData.text || ""
                                         : (waiting.modelData.content || "").replace(/<[^>]*>/g, "")
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: [waiting.modelData.why || "",
                           waiting.modelData.media_count > 0 ? qsTr("%n attachment(s)", "", waiting.modelData.media_count) : ""]
                          .filter((t) => !!t).join(" · ")
                    textFormat: Text.PlainText
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
            }
            Button {
                text: root.reviewing ? qsTr("Withdraw…") : qsTr("Put back on profile")
                flat: true
                onClicked: {
                    if (root.reviewing) {
                        withdraw.target = waiting.modelData.id
                        withdraw.open()
                    } else {
                        root.putBack(waiting.modelData.id)
                    }
                }
            }
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: parent.count === 0 && root.error.length === 0
                     && (!root.reviewing || session.nextcloudLoginAvailable)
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
                        textFormat: Text.PlainText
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
                        textFormat: Text.PlainText
                        text: root.section === "scheduled"
                              ? qsTr("Goes out %1").arg(entry.modelData.whenText)
                              : entry.modelData.queued ? qsTr("Waiting to be sent")
                              : [entry.modelData.replyTo ? qsTr("Reply to %1").arg(entry.modelData.replyTo) : "",
                                 entry.modelData.parts > 1 ? qsTr("Thread of %n", "", entry.modelData.parts) : "",
                                 entry.modelData.updatedText]
                                .filter((t) => !!t).join(" · ")
                    }
                    // G104 — what a sync between two devices left to say.
                    SettingsHint {
                        visible: !!entry.modelData.conflictCopy
                        text: qsTr("Changed on two devices at once. This is the older version, kept so nothing is lost.")
                    }
                    SettingsHint {
                        visible: entry.modelData.attachmentsLeft > 0
                        text: visible ? qsTr("%n attachment(s) stayed on the device this was written on.", "", entry.modelData.attachmentsLeft) : ""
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
            textFormat: Text.PlainText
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
                textFormat: Text.PlainText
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
        id: withdraw
        property string target: ""
        parent: Overlay.overlay
        x: (parent ? parent.width - width : 0) / 2
        y: (parent ? parent.height - height : 0) / 2
        width: 360
        modal: true
        title: qsTr("Withdraw this post?")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Withdraw")
        onAccepted: root.putBack(withdraw.target)
        contentItem: Text {
            text: qsTr("It is deleted rather than published. Nobody is told.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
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
