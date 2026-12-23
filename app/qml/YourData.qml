// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Settings → Nextcloud: a copy of the account (G88). Everything, as the ZIP
// archive the server builds, or one list as the CSV file Mastodon reads. An
// account too large to wait for is written into the person's own Files.
ServerSection {
    id: root
    property bool working: false
    property string said: ""
    readonly property var lists: [
        { kind: "following", title: qsTr("People you follow") },
        { kind: "followers", title: qsTr("People following you") },
        { kind: "blocks", title: qsTr("Blocked accounts") },
        { kind: "mutes", title: qsTr("Muted accounts") },
        { kind: "lists", title: qsTr("Your lists") },
        { kind: "bookmarks", title: qsTr("Bookmarks") },
        { kind: "domain_blocks", title: qsTr("Blocked servers") }
    ]

    onCleared: { root.working = false; root.said = "" }

    /// A download into the file chosen.
    function save(call, file) {
        root.working = true
        root.said = qsTr("Preparing your copy. This can take a few minutes; you can go on using the app.")
        root.ask(call, () => {
            root.working = false
            root.said = qsTr("Saved as %1.").arg(decodeURIComponent(String(file)).split("/").pop())
        }, (error) => { root.working = false; root.said = ""; root.error = error })
    }
    /// The server says whether the archive is small enough to wait for.
    function prepare() {
        root.working = true
        root.said = qsTr("Asking your server…")
        root.ask(session.pages.startExport(), (data) => {
            root.working = false
            if (data.direct) {
                root.said = ""
                saveAs.ask("", "", "zip")
            } else {
                root.said = qsTr("Your account is large, so your server is writing the archive into your Files, in %1. Nextcloud tells you when it is there.")
                    .arg(data.folder)
            }
        }, (error) => { root.working = false; root.said = ""; root.error = error })
    }

    RowLayout {
        spacing: Theme.s2
        Button {
            text: qsTr("Everything, as an archive…")
            enabled: !root.working
            onClicked: root.prepare()
        }
        Button {
            text: qsTr("One list, as a CSV file…")
            flat: true
            enabled: !root.working
            onClicked: listMenu.popup(this, 0, height)
            Menu {
                id: listMenu
                Repeater {
                    model: root.lists
                    delegate: MenuItem {
                        required property var modelData
                        text: modelData.title
                        onTriggered: saveAs.ask(modelData.kind, modelData.kind.replace("_", "-"), "csv")
                    }
                }
            }
        }
    }
    SettingsHint {
        visible: root.said.length > 0
        text: root.said
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    SettingsHint {
        text: qsTr("The archive holds your profile, posts, photos and videos, and the lists. It never holds your private key.")
    }

    FileDialog {
        id: saveAs
        /// "" for the whole archive.
        property string kind: ""
        function ask(kind, name, suffix) {
            saveAs.kind = kind
            saveAs.defaultSuffix = suffix
            saveAs.nameFilters = [suffix === "zip" ? qsTr("ZIP archives (*.zip)") : qsTr("CSV files (*.csv)")]
            saveAs.selectedFile = session.pages.suggestedFile(name, suffix)
            saveAs.open()
        }
        fileMode: FileDialog.SaveFile
        onAccepted: root.save(saveAs.kind.length === 0 ? session.pages.exportAccount(saveAs.selectedFile)
                                                       : session.pages.exportList(saveAs.kind, saveAs.selectedFile),
                              saveAs.selectedFile)
    }
}
