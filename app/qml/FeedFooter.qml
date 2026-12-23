// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// The foot of a mode's list: that more is on its way, or, where the mode
// picks its posts out itself and found none in the last stretch, the way to
// go on looking.
Item {
    id: root
    required property var feed
    /// The list it is the foot of.
    required property var view
    readonly property bool asks: root.feed.canLookFurther
        || (!root.feed.exhausted && !root.feed.loading && !root.feed.offline
            // Where it stands, not how high the content is: that counts it in,
            // and showing it would ask again whether to.
            && root.y - root.view.originY < root.view.height)
    readonly property bool shown: root.view.count > 0
                                  && (root.asks || root.feed.loading)
    width: root.view.width
    height: shown ? 44 : 0
    visible: shown

    Button {
        anchors.centerIn: parent
        flat: true
        enabled: !root.feed.loading
        text: root.feed.loading ? qsTr("Loading…") : qsTr("Look further back")
        font.pointSize: Theme.footnote
        onClicked: root.feed.loadOlder()
    }
}
