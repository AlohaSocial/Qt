// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick

// G33 — every attachment of a post, laid out by count: one at its own
// aspect (bounded), two side by side, three or four in a two-by-two grid,
// and a "+N" on the fourth when there are more. Each carries an ALT badge
// where it has a description and a quieter "No ALT" where it has none
// (Android's words); a screen reader hears the description or "Media
// without a description" (Apple's). Sensitive media is covered as one: one
// click reveals all of it, and only then does a click open the viewer.
Item {
    id: root

    /// TimelineModel's AttachmentsRole: [{url, preview, blurHash, aspect,
    /// description, isVideo, kind}].
    property var attachments: []
    property bool covered: false
    signal revealRequested()
    signal openRequested(int index)

    readonly property int count: root.attachments ? root.attachments.length : 0
    readonly property int shown: Math.min(root.count, 4)
    readonly property real firstAspect:
        root.count > 0 ? Math.max(0.8, root.attachments[0].aspect) : 4 / 3

    // Never taller than a single picture may be, however many there are.
    implicitHeight: root.count === 0 ? 0
                  : root.count === 1 ? Math.min(420, root.width / root.firstAspect)
                  : root.count === 2 ? Math.min(320, root.width * 9 / 16)
                  : Math.min(420, root.width * 3 / 4)

    Grid {
        id: grid
        anchors.fill: parent
        columns: root.count === 1 ? 1 : 2
        spacing: 2

        Repeater {
            model: root.shown
            delegate: Item {
                id: cell
                required property int index
                readonly property var item: root.attachments[cell.index]
                readonly property bool described:
                    typeof cell.item.description === "string" && cell.item.description.trim().length > 0
                readonly property bool moving: cell.item.isVideo
                readonly property bool gif: cell.item.animated === true

                width: root.count === 1 ? grid.width : (grid.width - grid.spacing) / 2
                height: root.count === 1 ? grid.height
                      : root.count === 2 ? grid.height
                      : (grid.height - grid.spacing) / 2

                Accessible.role: root.covered ? Accessible.Button : Accessible.Graphic
                Accessible.name: root.covered ? qsTr("Sensitive content. Show")
                               : cell.described ? cell.item.description
                               : qsTr("Media without a description")

                // G110 — the media's address drags out.
                DragOut {
                    anchors.fill: parent
                    z: 2
                    url: root.covered ? "" : (cell.item.url || "")
                }
                RemoteImage {
                    anchors.fill: parent
                    // A video's still is its preview; an image is itself, or
                    // its thumbnail where that fills the cell.
                    source: root.covered ? "" : (cell.moving || !cell.item.url
                                                 ? cell.item.preview : cell.item.url)
                    preview: root.covered ? "" : (cell.item.preview || "")
                    previewSize: cell.item.previewSize || Qt.size(0, 0)
                    blurHash: cell.item.blurHash
                    aspect: cell.item.aspect
                }

                // A GIF plays here, over its still; the fourth of more than
                // four is only there to say how many follow.
                Loader {
                    id: loop
                    anchors.fill: parent
                    active: cell.gif && !root.covered && !(cell.index === 3 && root.count > 4)
                    sourceComponent: InlineLoop {
                        source: cell.item.url
                        film: cell.moving
                        aspect: cell.item.aspect
                    }
                }

                // A video carries a play affordance; playback is the viewer's.
                Rectangle {
                    anchors.centerIn: parent
                    visible: cell.moving && !root.covered && !(loop.item && loop.item.playing)
                    width: 44; height: 44; radius: 22
                    color: Qt.rgba(0, 0, 0, 0.5)
                    Icon {
                        anchors.centerIn: parent
                        name: "play"
                        fallback: "▶"
                        color: "white"
                        size: 16
                    }
                }

                Row {
                    anchors { left: parent.left; bottom: parent.bottom; margins: Theme.s2 }
                    spacing: Theme.s1
                    visible: !root.covered
                    Rectangle {
                        width: altText.implicitWidth + Theme.s2
                        height: altText.implicitHeight + 4
                        radius: 4
                        color: Qt.rgba(0, 0, 0, cell.described ? 0.6 : 0.35)
                        Text {
                            id: altText
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: cell.described ? qsTr("ALT") : qsTr("No ALT")
                            color: "white"
                            opacity: cell.described ? 1 : 0.8
                            font.pointSize: Theme.caption
                            font.bold: cell.described
                        }
                    }
                    Rectangle {
                        visible: cell.gif
                        width: gifText.implicitWidth + Theme.s2
                        height: gifText.implicitHeight + 4
                        radius: 4
                        color: Qt.rgba(0, 0, 0, 0.6)
                        Text {
                            id: gifText
                            anchors.centerIn: parent
                            text: qsTr("GIF")
                            color: "white"
                            font.pointSize: Theme.caption
                            font.bold: true
                        }
                    }
                }

                // More than four: the fourth says how many more the viewer
                // holds.
                Rectangle {
                    anchors.fill: parent
                    visible: cell.index === 3 && root.count > 4 && !root.covered
                    color: Qt.rgba(0, 0, 0, 0.45)
                    Text {
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: "+" + (root.count - 4)
                        color: "white"
                        font.pointSize: Theme.title3
                        font.bold: true
                    }
                }

                HoverHandler { cursorShape: Qt.PointingHandCursor }
                KeyboardPress {
                    id: press
                    onPressed: root.covered ? root.revealRequested()
                                           : root.openRequested(cell.index)
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    // Revealing is consent, not a request to see it full
                    // screen: one click uncovers, the next opens.
                    onTapped: press.pressed()
                }
            }
        }
    }

    Rectangle {
        anchors.centerIn: parent
        visible: root.covered && root.count > 0
        width: reveal.implicitWidth + Theme.s4
        height: reveal.implicitHeight + Theme.s2
        radius: 14
        color: Qt.rgba(0, 0, 0, 0.6)
        Text {
            id: reveal
            anchors.centerIn: parent
            text: qsTr("Sensitive — click to show")
            color: "white"
            font.pointSize: Theme.caption
        }
    }
}
