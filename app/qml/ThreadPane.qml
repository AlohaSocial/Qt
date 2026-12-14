// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §5 — ancestors above, the focused status enlarged in the middle,
// descendants below as an indented tree with a thread line.
Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 38
            color: Theme.background
            visible: threadModel.count > 0
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
            RowLayout {
                anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s3 }
                Text {
                    Layout.fillWidth: true
                    text: threadModel.loading ? qsTr("Loading thread…")
                                              : qsTr("Thread")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Text {
                    text: "✕"
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    TapHandler { onTapped: session.closeThread() }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: threadModel
            reuseItems: true
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            // 05 §5 — the focused status scrolls to a stable position on
            // open, with ancestors already laid out above it, so it does not
            // jump once they arrive.
            onCountChanged: if (count > 0) {
                positionViewAtIndex(threadModel.focusedRow !== undefined
                                    ? threadModel.focusedRow : 0,
                                    ListView.Contain)
            }

            delegate: Item {
                id: entry
                required property string authorName
                required property string handle
                required property string avatarInitials
                required property int    avatarHue
                required property string avatarUrl
                required property string timeAgo
                required property string contentStyled
                required property string contentPlain
                required property string spoilerText
                required property bool   hasContentWarning
                required property int    depth
                required property bool   isFocused
                required property bool   isAncestor
                required property string repliesCount
                required property string favouritesCount
                required property int    attachmentCount
                required property string attachmentUrl
                required property string attachmentBlurHash
                required property real   attachmentAspect

                width: list.width
                implicitHeight: body.implicitHeight + Theme.s3 * 2

                Rectangle {
                    anchors.fill: parent
                    color: entry.isFocused ? Theme.surfaceRaised : "transparent"
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }

                // The thread line, drawn per indentation level.
                Repeater {
                    model: entry.depth
                    delegate: Rectangle {
                        required property int index
                        x: Theme.s3 + index * Theme.s3 + 8
                        y: 0
                        width: 1
                        height: entry.height
                        color: Theme.separator
                    }
                }

                ColumnLayout {
                    id: body
                    anchors {
                        left: parent.left
                        right: parent.right
                        top: parent.top
                        margins: Theme.s3
                        leftMargin: Theme.s3 + entry.depth * Theme.s3
                    }
                    spacing: Theme.s2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        Avatar {
                            initials: entry.avatarInitials
                            hue: entry.avatarHue
                            source: entry.avatarUrl
                            size: entry.isFocused ? 36 : 26
                        }
                        Text {
                            text: entry.authorName
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.maximumWidth: 150
                        }
                        Text {
                            Layout.fillWidth: true
                            text: entry.timeAgo
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            horizontalAlignment: Text.AlignRight
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: entry.hasContentWarning
                        text: entry.spoilerText
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        font.italic: true
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        text: entry.contentStyled
                        textFormat: Text.StyledText
                        wrapMode: Text.Wrap
                        color: Theme.label
                        // The focused status is enlarged; the rest of the
                        // thread is secondary to it.
                        font.pointSize: entry.isFocused ? Theme.body : Theme.footnote
                        lineHeight: 1.25
                        linkColor: Theme.accent
                    }

                    Loader {
                        Layout.fillWidth: true
                        active: entry.attachmentCount > 0
                        visible: active
                        sourceComponent: RemoteImage {
                            implicitHeight: Math.min(
                                200, width / Math.max(0.3, entry.attachmentAspect))
                            source: entry.attachmentUrl
                            blurHash: entry.attachmentBlurHash
                            aspect: entry.attachmentAspect
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s3
                        visible: entry.isFocused
                        Text {
                            text: "↩ " + entry.repliesCount
                            visible: entry.repliesCount.length > 0
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                        Text {
                            text: "★ " + entry.favouritesCount
                            visible: entry.favouritesCount.length > 0
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }
    }

    // 05 §11 — every list has three non-default states and each is designed.
    ColumnLayout {
        anchors.centerIn: parent
        width: parent.width - Theme.s6
        visible: threadModel.count === 0
        spacing: Theme.s2
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: threadModel.error.length > 0
                  ? threadModel.error
                  : qsTr("Select a post to see the thread")
            color: threadModel.error.length > 0 ? Theme.destructive
                                                : Theme.tertiaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }
}
