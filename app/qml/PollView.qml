// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §4 — a poll inside a status row. Two rules decide everything here:
//
//  - Results appear once the person has voted or the poll has closed. Before
//    that the options are buttons, not bars.
//  - A share is drawn only where the server sent a count. A poll with hidden
//    results sends none, and drawing 0% would be a claim nobody made.
//
// G36 — an open poll's counts move while the post sits on screen, so it can
// be read again.
ColumnLayout {
    id: root

    /// The map TimelineModel's PollRole produces.
    required property var poll
    /// Whether "Refresh results" can reach a server.
    property bool canRefresh: false
    signal vote(string pollId, var choices)
    signal refreshRequested(string pollId)

    property var pendingChoices: []
    readonly property bool hasPoll: root.poll !== undefined && root.poll !== null
    readonly property bool showResults: root.hasPoll && root.poll.showResults

    // Reused timeline rows represent different polls. A result refresh of
    // the same poll must not discard a choice the reader has not sent yet.
    readonly property string pollIdentity: root.hasPoll ? String(root.poll.id) : ""
    onPollIdentityChanged: root.pendingChoices = []

    spacing: Theme.s1

    Repeater {
        model: root.hasPoll ? root.poll.options : []
        delegate: Item {
            id: option
            required property int index
            required property var modelData
            readonly property bool picked: root.pendingChoices.indexOf(option.index) >= 0

            Layout.fillWidth: true
            implicitHeight: 28

            // Results view: a bar behind the label.
            Rectangle {
                anchors.fill: parent
                visible: root.showResults
                radius: 4
                color: Theme.surfaceRaised

                Rectangle {
                    anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                    width: option.modelData.hasCounts
                           ? Math.max(2, parent.width * option.modelData.share) : 0
                    radius: 4
                    color: option.modelData.chosen ? Theme.accent : Theme.accentMuted
                    opacity: option.modelData.chosen ? 0.35 : 1.0
                    Behavior on width {
                        enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.med }
                    }
                }
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s2
                              rightMargin: Theme.s2 }
                    spacing: Theme.s2
                    Icon {
                        visible: option.modelData.chosen
                        name: "check"
                        fallback: "✓"
                        color: Theme.accent
                        size: 14
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: option.modelData.title
                        color: Theme.label
                        font.pointSize: Theme.caption
                        font.bold: option.modelData.chosen
                        elide: Text.ElideRight
                    }
                    Text {
                        // No count from the server means no percentage here.
                        visible: option.modelData.hasCounts
                        textFormat: Text.PlainText
                        text: Math.round(option.modelData.share * 100) + "%"
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                    }
                }
            }

            // Voting view: the options are buttons.
            Rectangle {
                anchors.fill: parent
                visible: !root.showResults
                radius: 4
                color: option.picked ? Theme.accentMuted : "transparent"
                border.width: 1
                border.color: option.picked ? Theme.accent : Theme.separator

                Accessible.role: Accessible.CheckBox
                Accessible.name: option.modelData.title
                Accessible.checked: option.picked

                HoverHandler { cursorShape: Qt.PointingHandCursor }
                KeyboardPress {
                    id: press
                    onPressed: {
                        let next = root.pendingChoices.slice()
                        const at = next.indexOf(option.index)
                        if (at >= 0) {
                            next.splice(at, 1)
                        } else if (root.poll.multiple) {
                            next.push(option.index)
                        } else {
                            // A single-choice poll replaces rather than adds:
                            // two selections would be silently truncated by
                            // the server.
                            next = [option.index]
                        }
                        root.pendingChoices = next
                    }
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: press.pressed()
                }

                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s2
                              rightMargin: Theme.s2 }
                    spacing: Theme.s2
                    Text {
                        textFormat: Text.PlainText
                        text: root.poll.multiple ? "▢" : "○"
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: option.modelData.title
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
            visible: root.hasPoll && !root.showResults
            enabled: root.pendingChoices.length > 0
            text: qsTr("Vote")
            flat: true
            onClicked: {
                root.vote(root.poll.id, root.pendingChoices)
                root.pendingChoices = []
            }
        }
        // The web app's words: "%n votes · Closed" or "· Ends {date}".
        Text {
            // Never wider than its room: it would push the whole post out of it.
            Layout.fillWidth: true
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: !root.hasPoll ? ""
                  : qsTr("%n vote(s)", "", root.poll.votersCount >= 0 ? root.poll.votersCount
                                                                      : root.poll.votesCount)
                    + (root.poll.expired ? " · " + qsTr("Closed")
                       : root.poll.endsText.length > 0 ? " · " + root.poll.endsText : "")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
        // G36 — an open poll is read again on request.
        Icon {
            visible: root.hasPoll && !root.poll.expired && root.canRefresh
            name: "refresh"
            fallback: "⟳"
            color: refreshHover.hovered ? Theme.secondaryLabel : Theme.tertiaryLabel
            size: 14
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Refresh results")
            HoverHandler { id: refreshHover; cursorShape: Qt.PointingHandCursor }
            ToolTip.visible: refreshHover.hovered
            ToolTip.text: qsTr("Refresh results")
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.refreshRequested(root.poll.id) }
            KeyboardPress { outset: 4; onPressed: root.refreshRequested(root.poll.id) }
        }
    }
}
