// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G11 — a post liked, boosted or bookmarked as another account on this
// computer, without switching to it.
Popup {
    id: root
    property string statusId: ""
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, (parent ? parent.width : 440) - Theme.s5)
    padding: Theme.s4

    function openFor(id) { root.statusId = id; root.open() }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s2
        Text { text: qsTr("As Another Account"); color: Theme.label; font.pointSize: Theme.headline; font.weight: Font.DemiBold }
        Text {
            Layout.fillWidth: true
            text: qsTr("The post is looked up on that account's server, then favorited, boosted or bookmarked there.")
            color: Theme.secondaryLabel; font.pointSize: Theme.caption; wrapMode: Text.Wrap
        }
        Repeater {
            model: session.accounts.count
            delegate: RowLayout {
                id: other
                required property int index
                readonly property var account: session.accounts.get(index)
                Layout.fillWidth: true
                visible: !other.account.active
                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: other.account.handle; color: Theme.label
                       font.pointSize: Theme.body; elide: Text.ElideRight }
                Button { text: qsTr("Favorite"); flat: true
                         onClicked: { session.actAs(session.accounts.idAt(other.index), root.statusId, "favourite"); root.close() } }
                Button { text: qsTr("Boost"); flat: true
                         onClicked: { session.actAs(session.accounts.idAt(other.index), root.statusId, "reblog"); root.close() } }
                Button { text: qsTr("Bookmark"); flat: true
                         onClicked: { session.actAs(session.accounts.idAt(other.index), root.statusId, "bookmark"); root.close() } }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Close"); onClicked: root.close() }
        }
    }
}
