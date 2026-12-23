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
    /// The whole list fits its view. Measured once the list is laid out: new
    /// posts are counted before they have their place, and for a moment
    /// everything would seem to fit.
    property bool fits: false
    readonly property bool asks: root.feed.canLookFurther
        || (root.fits && !root.feed.exhausted && !root.feed.loading && !root.feed.offline)
    readonly property bool shown: root.view.count > 0
                                  && (root.asks || root.feed.loading)
    width: root.view.width
    height: shown ? 44 : 0
    visible: shown

    function measure() {
        root.fits = root.view.count > 0 && root.view.height > 0
                    && root.y - root.view.originY < root.view.height
    }
    onYChanged: Qt.callLater(root.measure)
    Component.onCompleted: Qt.callLater(root.measure)
    Connections {
        target: root.view
        function onCountChanged() { Qt.callLater(root.measure) }
        function onHeightChanged() { Qt.callLater(root.measure) }
        function onOriginYChanged() { Qt.callLater(root.measure) }
    }

    Button {
        anchors.centerIn: parent
        flat: true
        enabled: !root.feed.loading
        text: root.feed.loading ? qsTr("Loading…") : qsTr("Look further back")
        font.pointSize: Theme.footnote
        onClicked: root.feed.loadOlder()
    }
}
