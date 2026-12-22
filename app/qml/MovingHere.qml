// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Moving here from an account elsewhere: who that is, what to bring over,
// and telling the old server to send the followers along. The old server is
// told by the person themselves, in their browser; this waits for it.
ServerSection {
    id: root
    readonly property var moving: session.pages.moving
    /// The old account as its server shows it.
    property var found: null
    /// Asked for already: the alias is set and the rest is queued.
    property bool begun: false
    /// {status, acct, code, error} of the last step.
    property var finish: null
    /// Something was queued; the list of imports has news.
    signal queued()

    onLoadRequested: root.check()
    onCleared: { root.found = null; root.begun = false; root.finish = null }

    function refused(error, call) { root.error = root.moving.reason(call.code, error) }
    function check() {
        root.moving.finishStatus().finished.connect((ok, data) => { if (ok) root.finish = data })
    }
    function look() {
        root.found = null
        root.begun = false
        root.ask(root.moving.inspect(handle.text), (account) => root.found = account, root.refused)
    }

    Timer {
        interval: 3000; repeat: true
        running: root.visible && !!root.finish && root.finish.status === "pending"
        onTriggered: root.check()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        TextField {
            id: handle
            Layout.fillWidth: true
            placeholderText: "old@server.example"
            Accessible.name: qsTr("Your old account's address")
            onAccepted: if (lookButton.enabled) root.look()
        }
        Button {
            id: lookButton
            text: qsTr("Look it up")
            enabled: handle.text.trim().length > 2 && root.pending === 0
            onClicked: root.look()
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.found
        spacing: Theme.s1
        PersonLine {
            person: root.found ? { display_name: root.found.name, acct: root.found.acct, avatar: root.found.avatar } : ({ acct: "" })
            onClicked: session.openUrl(root.found.url)
        }
        CheckBox {
            id: follows
            checked: true
            enabled: !!root.found && root.found.following.readable && !root.begun
            text: Theme.plain(!root.found ? "" : qsTr("Follow who it follows (%1)").arg(root.found.following.total)
                  + (root.found.following.readable ? "" : " " + qsTr("· hidden there; use its export file")))
        }
        CheckBox {
            id: posts
            checked: true
            enabled: !!root.found && root.found.posts.readable && !root.begun
            text: Theme.plain(!root.found ? "" : qsTr("Bring its public posts over (%1)").arg(root.found.posts.total)
                  + (root.found.posts.readable ? "" : " " + qsTr("· hidden there; use its export file")))
        }
        CheckBox {
            id: media
            checked: true
            enabled: posts.enabled && posts.checked
            text: qsTr("Fetch the photos and videos too")
        }
        Button {
            visible: !root.begun
            text: Theme.plain(root.found ? qsTr("Move here from %1").arg("@" + root.found.acct) : "")
            enabled: root.pending === 0
            onClicked: root.ask(root.moving.moveHere(root.found.acct, follows.enabled && follows.checked,
                                                     posts.enabled && posts.checked, media.checked),
                                () => { root.begun = true; root.queued() }, root.refused)
        }
        SettingsHint {
            visible: root.begun
            text: qsTr("Follows and posts are copied a few at a time; the imports above say how far it got. The followers themselves come when the old server is told to move.")
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        Button {
            visible: root.begun && !!root.found && root.found.finishable
            text: Theme.plain(root.found ? qsTr("Tell %1 to move its followers…").arg("@" + root.found.acct) : "")
            Accessible.description: qsTr("Opens the old server in your browser")
            enabled: root.pending === 0
            onClicked: root.ask(root.moving.finishMoveHere(root.found.acct),
                                (address) => { session.openLinkInBrowser(address); root.check() }, root.refused)
        }
        SettingsHint {
            visible: root.begun && !!root.found && !root.found.finishable
            text: qsTr("This account is an alias of the old one's now. On the old server, choose to move and name this account; its followers come along.")
        }
    }
    SettingsHint {
        visible: !!root.finish && root.finish.status !== "none"
        text: !root.finish ? "" : root.finish.status === "pending" ? qsTr("Waiting for %1 to confirm the move.").arg("@" + root.finish.acct)
            : root.finish.status === "done" ? qsTr("%1 has moved its followers here.").arg("@" + root.finish.acct)
            : qsTr("The move did not finish.") + " " + root.moving.reason(root.finish.code, root.finish.error)
        textFormat: Text.PlainText
        color: !!root.finish && root.finish.status === "failed" ? Theme.destructive : Theme.label
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
