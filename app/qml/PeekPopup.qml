// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G41 — Quick Look: Space on a selected post shows it whole, over the list;
// Space or Escape closes it, Return opens the thread.
Popup {
    id: root
    property string statusId: ""
    property var card: ({})
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, (parent ? parent.width : 520) - Theme.s6)
    padding: 0
    modal: false
    focus: true
    background: Item {}

    function peek(id) {
        if (root.opened && root.statusId === id) { root.close(); return }
        root.statusId = id
        root.card = session.statusCard(id)
        if (root.card.author !== undefined) root.open()
    }

    contentItem: PostCard {
        card: root.card
        folded: (root.card.warning || "").length > 0 && !settings.alwaysExpandContentWarnings
        Accessible.role: Accessible.Dialog
        Accessible.name: root.card.author === undefined ? "" : [root.card.author, root.card.warning,
                         folded ? "" : root.card.plain, root.card.date].filter((s) => s).join(", ")
        border.color: Theme.separator
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Escape) { root.close(); event.accepted = true }
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                session.openThread(root.statusId); root.close(); event.accepted = true
            }
        }
        focus: true
    }
}
