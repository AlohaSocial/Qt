// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §4 — a poll inside a status row. Two rules decide everything here:
//
//  - Results appear once the person has voted or the poll has closed. Before
//    that the options are buttons, not bars.
//  - A share is drawn only where the server sent a count. A poll with hidden
//    results sends none, and drawing 0% would be a claim nobody made.
ColumnLayout {
    id: root

    /// The map TimelineModel's PollRole produces.
    required property var poll
    signal vote(string pollId, var choices)

    property var pendingChoices: []

    spacing: Theme.s1

    Repeater {
        model: root.poll ? root.poll.options : []
        delegate: Item {
            required property int index
            required property var modelData

            Layout.fillWidth: true
            implicitHeight: 28

            // Results view: a bar behind the label.
            Rectangle {
                anchors.fill: parent
                visible: root.poll.showResults
                radius: 4
                color: Theme.surfaceRaised

                Rectangle {
                    anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                    width: modelData.hasCounts
                           ? Math.max(2, parent.width * modelData.share) : 0
                    radius: 4
                    color: modelData.chosen ? Theme.accent : Theme.accentMuted
                    opacity: modelData.chosen ? 0.35 : 1.0
                    Behavior on width {
                        enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.med }
                    }
                }
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s2
                              rightMargin: Theme.s2 }
                    spacing: Theme.s2
                    Text {
                        visible: modelData.chosen
                        text: "✓"
                        color: Theme.accent
                        font.pointSize: Theme.caption
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title
                        color: Theme.label
                        font.pointSize: Theme.caption
                        font.bold: modelData.chosen
                        elide: Text.ElideRight
                    }
                    Text {
                        // No count from the server means no percentage here.
                        visible: modelData.hasCounts
                        text: Math.round(modelData.share * 100) + "%"
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                }
            }

            // Voting view: the options are buttons.
            Rectangle {
                anchors.fill: parent
                visible: !root.poll.showResults
                radius: 4
                color: root.pendingChoices.indexOf(index) >= 0
                       ? Theme.accentMuted : "transparent"
                border.width: 1
                border.color: root.pendingChoices.indexOf(index) >= 0
                              ? Theme.accent : Theme.separator

                Accessible.role: Accessible.CheckBox
                Accessible.name: modelData.title
                Accessible.checked: root.pendingChoices.indexOf(index) >= 0

                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        let next = root.pendingChoices.slice()
                        const at = next.indexOf(index)
                        if (at >= 0) {
                            next.splice(at, 1)
                        } else if (root.poll.multiple) {
                            next.push(index)
                        } else {
                            // A single-choice poll replaces rather than adds:
                            // two selections would be silently truncated by
                            // the server.
                            next = [index]
                        }
                        root.pendingChoices = next
                    }
                }

                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s2
                              rightMargin: Theme.s2 }
                    spacing: Theme.s2
                    Text {
                        text: root.poll.multiple ? "▢" : "○"
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title
                        color: Theme.label
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s1
        spacing: Theme.s2

        Button {
            // Coerced: `root.poll && ...` yields undefined rather than false
            // when there is no poll, and `visible` will not take that.
            visible: root.poll !== undefined && root.poll !== null
                     && !root.poll.showResults
            enabled: root.pendingChoices.length > 0
            text: qsTr("Vote")
            flat: true
            onClicked: {
                root.vote(root.poll.id, root.pendingChoices)
                root.pendingChoices = []
            }
        }
        Text {
            text: root.poll
                  ? (root.poll.votersCount >= 0
                     ? qsTr("%n vote(s) · %1", "", root.poll.votersCount)
                       .arg(root.poll.expired ? qsTr("closed") : qsTr("open"))
                     : qsTr("%n vote(s) · %1", "", root.poll.votesCount)
                       .arg(root.poll.expired ? qsTr("closed") : qsTr("open")))
                  : ""
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
        Item { Layout.fillWidth: true }
    }
}
