// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window

// 05 §3 — an icon by meaning ("reply", "boost", "settings"), drawn as the
// platform draws it: SF Symbols, Segoe Fluent Icons, the desktop's icon
// theme. Where the platform has no picture, the text glyph stands in, so
// nothing ever disappears.
Item {
    id: root
    /// A name from platform::iconTable().
    property string name: ""
    property real size: 16
    property color color: Theme.label
    /// The glyph drawn when no picture exists.
    property string fallback: ""

    implicitWidth: root.size
    implicitHeight: root.size
    Accessible.ignored: true

    // Always its own size, centred: a button may stretch the item.
    Image {
        id: picture
        anchors.centerIn: parent
        width: root.size
        height: root.size
        // The colour without its "#", which a URL would read as a fragment.
        source: root.name !== "" ? "image://icon/" + root.name + "/" + root.color.toString().substring(1) : ""
        sourceSize: Qt.size(Math.ceil(root.size * Screen.devicePixelRatio),
                            Math.ceil(root.size * Screen.devicePixelRatio))
        fillMode: Image.PreserveAspectFit
        smooth: true
        visible: picture.status === Image.Ready
    }
    Text {
        anchors.centerIn: parent
        visible: picture.status !== Image.Ready
        textFormat: Text.PlainText
        text: root.fallback
        color: root.color
        font.pixelSize: root.size * 0.9
    }
}
