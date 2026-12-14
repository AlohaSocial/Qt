// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Batch 11 — Settings → Nextcloud: the Nextcloud underneath the account
// (G102, G104), the switches Nextcloud Social keeps on the server (G87),
// and the account's tools there (G88: video channels, apps with access,
// moving your data out).
ColumnLayout {
    id: root
    readonly property var nc: session.nextcloud
    readonly property bool social: session.signedIn && session.isNextcloud()
    spacing: Theme.s2

    // -- G102, G104 ------------------------------------------------------------
    SettingsLabel { text: qsTr("Your Nextcloud") }
    Text {
        Layout.fillWidth: true
        text: root.nc.connected ? qsTr("Connected as %1 on %2").arg(root.nc.user).arg(root.nc.server)
                                : qsTr("Connect the Nextcloud your account lives on to attach files from "
                                       + "it, save photos to it, keep drafts in sync and start Talk calls.")
        color: Theme.label
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    RowLayout {
        visible: !root.nc.connected
        TextField {
            id: serverField
            Layout.preferredWidth: 280
            placeholderText: session.apiBase.length > 0 ? session.apiBase : qsTr("cloud.example.com")
        }
        Button {
            text: root.nc.connecting ? qsTr("Waiting for the browser…") : qsTr("Connect…")
            highlighted: true
            enabled: session.signedIn && !root.nc.connecting
            onClicked: root.nc.connectTo(serverField.text)
        }
        Button { visible: root.nc.connecting; text: qsTr("Cancel"); flat: true; onClicked: root.nc.cancel() }
    }
    Text {
        visible: root.nc.error.length > 0
        text: root.nc.error
        color: Theme.destructive
        font.pointSize: Theme.caption
    }
    CheckBox {
        visible: root.nc.connected
        text: qsTr("Keep drafts in sync through Nextcloud")
        checked: root.nc.syncDrafts
        onToggled: root.nc.syncDrafts = checked
    }
    // G97–G99 — the server's Assistant, never the app's own AI (docs/10).
    CheckBox {
        visible: root.nc.connected
        text: qsTr("Use your Nextcloud Assistant")
        checked: root.nc.assistantEnabled
        onToggled: root.nc.assistantEnabled = checked
    }
    SettingsHint {
        visible: root.nc.connected
        text: !root.nc.assistantEnabled
              ? qsTr("Offers Rewrite in the composer, Describe for pictures and Summarize for threads. "
                     + "Only what you press it for goes to your Nextcloud, which uses the AI provider its "
                     + "administrator chose.")
              : root.nc.assistantTasks.length === 0
                ? qsTr("Your Nextcloud has no Assistant tasks set up, so nothing is offered.")
                : qsTr("Only what you press Rewrite, Describe or Summarize for goes to your Nextcloud.")
    }
    Button {
        visible: root.nc.connected
        text: qsTr("Disconnect")
        onClicked: root.nc.disconnectFromServer()
    }

    // -- G87: the server's own switches -----------------------------------------
    SettingsSeparator { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("On your server") }
    Repeater {
        model: root.social ? [
            { path: "api/v1/social/ai_content", key: "label", label: qsTr("Label posts made with AI"),
              hint: qsTr("Posts marked as made with AI carry a label for everyone.") },
            { path: "api/v1/social/files_comments", key: "enabled", label: qsTr("Comments on shared files"),
              hint: qsTr("Comments on files you share in Nextcloud appear here as replies.") },
            { path: "api/v1/social/notification_delivery", key: "push", label: qsTr("Deliver notifications to Nextcloud"),
              hint: qsTr("Activities also show in Nextcloud's own notifications.") },
            { path: "api/v1/social/direct_messages", key: "enabled", label: qsTr("Direct messages from anyone"),
              hint: qsTr("Off: only people you follow can start a conversation with you.") }
        ] : []
        delegate: ColumnLayout {
            id: serverSwitch
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            property var state: ({})
            property bool loaded: false
            Component.onCompleted: {
                const call = session.api("GET", serverSwitch.modelData.path)
                call.finished.connect((ok, data) => { if (ok) { serverSwitch.state = data; serverSwitch.loaded = true } })
            }
            CheckBox {
                text: serverSwitch.modelData.label
                enabled: serverSwitch.loaded
                // The first boolean in the answer, whatever the route calls it.
                checked: {
                    const s = serverSwitch.state
                    if (s[serverSwitch.modelData.key] !== undefined) return !!s[serverSwitch.modelData.key]
                    for (const k in s) if (typeof s[k] === "boolean") return s[k]
                    return false
                }
                onToggled: {
                    let key = serverSwitch.modelData.key
                    if (serverSwitch.state[key] === undefined) {
                        for (const k in serverSwitch.state) if (typeof serverSwitch.state[k] === "boolean") { key = k; break }
                    }
                    const body = {}
                    body[key] = checked
                    session.api("PATCH", serverSwitch.modelData.path, body)
                }
            }
            SettingsHint { text: serverSwitch.modelData.hint }
        }
    }

    // -- Backup into your Files (social#3247; Apple and Android have it) --------
    // The server writes an export of the account into the person's own
    // Nextcloud Files, daily or weekly (session.backup, AccountBackup). A
    // server without it answers 404 and the section stays hidden.
    ColumnLayout {
        id: backup
        readonly property var b: session.backup
        Layout.fillWidth: true
        spacing: Theme.s2
        visible: root.social && backup.b.available

        function when(t) {
            return t.toLocaleDateString(Qt.locale(), Locale.LongFormat) + ", "
                 + t.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
        }

        SettingsSeparator {}
        SettingsLabel { text: qsTr("Backup") }
        CheckBox {
            Layout.fillWidth: true
            text: qsTr("Back up my account into my Files")
            enabled: !backup.b.saving
            checked: backup.b.enabled
            onToggled: backup.b.setEnabled(checked)
        }
        RowLayout {
            Layout.fillWidth: true
            visible: backup.b.enabled
            Text { text: qsTr("How often"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            ComboBox {
                readonly property var keys: ["daily", "weekly"]
                model: [qsTr("Daily"), qsTr("Weekly")]
                enabled: !backup.b.saving
                currentIndex: Math.max(0, keys.indexOf(backup.b.frequency))
                onActivated: (index) => backup.b.setFrequency(keys[index])
                Accessible.name: qsTr("How often")
            }
            Item { Layout.fillWidth: true }
            Button {
                text: backup.b.running ? qsTr("Backing up…") : qsTr("Back up now")
                enabled: !backup.b.running
                onClicked: backup.b.runNow()
            }
        }
        SettingsHint {
            text: {
                const lines = []
                if (!isNaN(backup.b.lastBackupAt))
                    lines.push(qsTr("Last backup: %1").arg(backup.when(backup.b.lastBackupAt)))
                if (backup.b.enabled && !isNaN(backup.b.nextBackupAt))
                    lines.push(qsTr("Next backup: %1").arg(backup.when(backup.b.nextBackupAt)))
                if (backup.b.folder.length > 0)
                    lines.push(qsTr("Kept in %1, the newest %n of them.", "", backup.b.keep).arg(backup.b.folder))
                if (lines.length === 0)
                    lines.push(qsTr("Your posts, follows, lists and settings, written into your own Files by your server."))
                return lines.join("\n")
            }
        }
        SettingsHint {
            visible: backup.b.lastError.length > 0
            text: qsTr("The last backup failed: %1").arg(backup.b.lastError)
            color: Theme.destructive
        }
    }

    // -- G88: account tools ------------------------------------------------------
    SettingsSeparator { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("Apps with access to your account") }
    ColumnLayout {
        id: apps
        visible: root.social
        Layout.fillWidth: true
        property var list: []
        function load() {
            const call = session.api("GET", "api/v1/authorized_apps")
            call.finished.connect((ok, data) => { if (ok) apps.list = data })
        }
        Component.onCompleted: if (root.social) apps.load()
        Repeater {
            model: apps.list
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; text: modelData.name || modelData.client_name || qsTr("An app")
                       color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                Button { text: qsTr("Revoke"); flat: true
                         onClicked: { const c = session.api("DELETE", "api/v1/authorized_apps/" + modelData.id)
                                      c.finished.connect(() => apps.load()) } }
            }
        }
    }
    SettingsLabel { visible: root.social; text: qsTr("Video channels") }
    ColumnLayout {
        id: channels
        visible: root.social
        Layout.fillWidth: true
        property var list: []
        function load() {
            const call = session.api("GET", "api/v1/channels")
            call.finished.connect((ok, data) => { if (ok) channels.list = data })
        }
        Component.onCompleted: if (root.social) channels.load()
        Repeater {
            model: channels.list
            delegate: Text {
                required property var modelData
                text: (modelData.display_name || modelData.name) + (modelData.description ? " — " + modelData.description : "")
                color: Theme.label
                font.pointSize: Theme.footnote
            }
        }
        RowLayout {
            TextField { id: channelName; Layout.preferredWidth: 220; placeholderText: qsTr("New channel name") }
            Button {
                text: qsTr("Create")
                enabled: channelName.text.trim().length > 0
                onClicked: { const c = session.api("POST", "api/v1/channels", { display_name: channelName.text.trim() })
                             c.finished.connect(() => { channelName.clear(); channels.load() }) }
            }
        }
    }
    SettingsLabel { visible: root.social; text: qsTr("Your data") }
    RowLayout {
        visible: root.social
        Button {
            text: qsTr("Export your posts and people…")
            onClicked: exportFile.open()
        }
    }
    SettingsHint {
        visible: root.social
        text: qsTr("Moving to or from another server, and deleting the account, are done on "
                   + "the web, where your server can ask who you are.")
    }
    FileDialog {
        id: exportFile
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        onAccepted: {
            const target = selectedFile
            const call = session.api("GET", "api/v1/migration/export")
            call.finished.connect((ok, data) => {
                if (ok) session.saveTextFile(target, typeof data === "string" ? data : JSON.stringify(data, null, 2))
            })
        }
    }
}
