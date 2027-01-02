// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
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
        textFormat: Text.PlainText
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
            Accessible.name: placeholderText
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
        textFormat: Text.PlainText
        text: root.nc.error
        color: Theme.destructive
        font.pointSize: Theme.caption
    }
    SettingsCheckBox {
        visible: root.nc.connected
        text: qsTr("Sync drafts")
        checked: root.nc.syncDrafts
        onToggled: root.nc.syncDrafts = checked
    }
    SettingsHint {
        visible: root.nc.connected
        text: qsTr("Keeps your drafts in the Aloha Social/Drafts folder of your Nextcloud, so a post started here can be finished in the browser or on another device. Photos already uploaded go with them.")
    }
    SettingsHint {
        readonly property var sync: root.nc.draftSync
        visible: root.nc.connected && root.nc.syncDrafts && text.length > 0
        text: sync.error.length > 0 ? sync.error : sync.running ? qsTr("Syncing drafts…")
              : isNaN(sync.lastSynced) ? ""
              : qsTr("Last synced %1").arg(sync.lastSynced.toLocaleString(Qt.locale(), Locale.ShortFormat))
        color: sync.error.length > 0 ? Theme.destructive : Theme.tertiaryLabel
    }
    // G97–G99 — the server's Assistant, never the app's own AI (docs/10).
    SettingsCheckBox {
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

    // -- G87: what the server keeps ----------------------------------------------
    SettingsSeparator { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("On your server") }
    ServerSwitches { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("When Nextcloud tells you") }
    DeliverySettings { visible: root.social }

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
        SettingsCheckBox {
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
    AuthorizedApps { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("Video channels") }
    VideoChannels { visible: root.social }
    SettingsLabel { visible: root.social; text: qsTr("Take a copy") }
    YourData { visible: root.social }
    Button {
        visible: root.social
        text: qsTr("Moving your account…")
        flat: true
        onClicked: session.pages.open("moving")
    }
    Button {
        visible: root.social
        text: qsTr("Delete this Social account…")
        flat: true
        onClicked: session.pages.open("delete-account")
    }
}
