// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 07 §1 — who the post goes out as. Shown when there is a choice (a second
// account, a team), and always when the author isn't the account on screen.
AbstractButton {
    id: root

    /// The reason the last try to change the author failed.
    signal failed(string reason)

    readonly property bool hasTeams: composer.teams.length > 0 && composer.mode !== "edit"
    readonly property bool hasChoice: composer.accounts.length > 1 || root.hasTeams
    readonly property var team: composer.teams.find(t => t.handle === composer.postAs) ?? null
    readonly property string who: composer.postAs.length > 0
                                  ? (root.team ? root.team.name : "@" + composer.postAs)
                                  : "@" + composer.author.handle

    visible: root.hasChoice || !composer.authorIsShown || composer.postAs.length > 0
    enabled: root.hasChoice && !composer.posting && !composer.switchingAccount
    implicitHeight: 28
    implicitWidth: row.implicitWidth + Theme.s2 * 2
    leftPadding: Theme.s2
    rightPadding: Theme.s2
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.ButtonMenu
    Accessible.name: qsTr("Posting as %1").arg(root.who)
    Accessible.description: qsTr("Choose another of your accounts to post from.")
    ToolTip.text: Theme.plain(Accessible.description)
    ToolTip.visible: hovered && enabled && !menu.visible
    ToolTip.delay: 800

    background: Rectangle {
        radius: Theme.radius
        color: root.enabled && (root.hovered || root.down) ? Theme.surfaceRaised : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
    contentItem: RowLayout {
        id: row
        spacing: Theme.s2
        Avatar {
            size: 20
            initials: root.who.replace("@", "").charAt(0).toUpperCase()
            source: (root.team ? root.team.avatar : composer.author.avatar) ?? ""
            Accessible.ignored: true
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Posting as %1").arg(root.who)
            textFormat: Text.PlainText
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            elide: Text.ElideRight
        }
        Text {
            visible: root.hasChoice && !composer.switchingAccount
            text: "▾"
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
            Accessible.ignored: true
        }
        BusyIndicator {
            visible: composer.switchingAccount
            running: visible
            implicitWidth: 16
            implicitHeight: 16
            Accessible.name: qsTr("Looking for the post on the other server…")
        }
    }

    onClicked: menu.popup(root, 0, root.height)
    Keys.onDownPressed: if (enabled) menu.popup(root, 0, root.height)

    Menu {
        id: menu
        title: qsTr("Post as")
        width: composer.accountProblem.length > 0 ? 340 : 240

        // One list, so that the order is the one written here.
        Repeater {
            model: composer.accounts.map(a => ({ kind: "account", key: a.id, label: "@" + a.handle }))
                .concat(composer.accounts.length > 1 && composer.accountProblem.length > 0
                        ? [{ kind: "reason", key: "", label: composer.accountProblem }] : [])
                .concat(root.hasTeams
                        ? composer.teams.map(t => ({ kind: "team", key: t.handle,
                                                     label: qsTr("%1 (team)").arg(t.name) })) : [])
            delegate: MenuItem {
                id: entry
                required property var modelData
                readonly property bool own: modelData.kind === "account" && modelData.key === composer.author.id
                readonly property bool current: modelData.kind === "team"
                    ? composer.postAs === modelData.key : own && composer.postAs.length === 0
                text: Theme.plain(modelData.label)
                checkable: modelData.kind !== "reason"
                checked: current
                // Going back from a team to its owner is always possible.
                enabled: modelData.kind === "team" || own
                         || (modelData.kind === "account" && composer.accountProblem.length === 0)
                onTriggered: {
                    composer.postAs = modelData.kind === "team" ? modelData.key : ""
                    if (modelData.kind === "account" && !own) {
                        composer.postFrom(modelData.key)
                    }
                    checked = Qt.binding(() => entry.current)
                }
            }
        }
    }

    Connections {
        target: composer
        function onAccountError(reason) { root.failed(reason) }
        function onAuthorChanged() { if (root.Window.window?.visible) composer.loadTeams() }
    }
}
