// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Aloha.Media

// G19 — stories full-window: a bar per story across the top, a click on
// the left third goes back and elsewhere forward, ← and →, Space or a held
// press pauses, Esc closes. Each is marked seen as it shows; one's own say
// how many watched and can be ended early.
Popup {
    id: root
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: parent ? parent.width : 800
    height: parent ? parent.height : 600
    modal: true
    padding: 0
    focus: true
    closePolicy: Popup.CloseOnEscape

    property var rail: []
    property int person: 0
    property int story: 0
    property real elapsed: 0
    property bool paused: false
    /// Paused, or somebody is writing, reading who watched, or being asked.
    readonly property bool waiting: root.paused || bar.busy || people.opened || endIt.opened
    readonly property bool own: root.rail.length > root.person && root.rail[root.person].own
    readonly property var current: root.rail.length > root.person
                                   ? root.rail[root.person].stories[root.story] : null

    function play(rail, personIndex) {
        root.rail = rail
        root.person = personIndex
        root.story = 0
        root.elapsed = 0
        root.open()
        root.forceActiveFocus()
        root.markSeen()
        // The one watched last is still in the player, stopped.
        if (video.visible) video.play()
    }
    function markSeen() { if (root.current) session.stories.markSeen(root.current.id) }
    function next() {
        root.elapsed = 0
        if (root.story + 1 < root.rail[root.person].stories.length) {
            root.story++
        } else if (root.person + 1 < root.rail.length) {
            root.person++
            root.story = 0
        } else {
            root.close()
            return
        }
        root.markSeen()
    }
    function previous() {
        root.elapsed = 0
        if (root.story > 0) {
            root.story--
        } else if (root.person > 0) {
            root.person--
            root.story = root.rail[root.person].stories.length - 1
        }
    }
    onClosed: {
        video.stop()
        root.paused = false
        session.stories.refresh()
    }
    onWaitingChanged: if (root.opened && video.visible) root.waiting ? video.pause() : video.play()
    onCurrentChanged: bar.clear()
    // Settings → Reading → Start videos muted, until the button says otherwise.
    property bool muted: settings.startMuted

    Timer {
        interval: 100
        repeat: true
        running: root.opened && !root.waiting && root.current !== null && !root.current.video
        onTriggered: {
            root.elapsed += 0.1
            if (root.elapsed >= root.current.duration) root.next()
        }
    }

    background: Rectangle { color: "black" }
    contentItem: Item {
        id: stage
        focus: true
        Keys.onLeftPressed: root.previous()
        Keys.onRightPressed: root.next()
        Keys.onSpacePressed: root.paused = !root.paused
        Image {
            anchors.fill: parent
            visible: root.current !== null && !root.current.video
            source: root.current && !root.current.video ? root.current.url : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }
        MpvPlayer {
            id: video
            anchors.fill: parent
            visible: root.current !== null && root.current.video
            source: root.current && root.current.video ? root.current.url : ""
            loop: false
            muted: root.muted
            onReadyChanged: if (ready && visible && root.opened && !root.waiting) play()
            onFinished: root.next()
        }
        PauseWhenHidden { onHidden: root.paused = true }
        // Where in the run of this person's stories.
        Row {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s3 }
            spacing: 4
            Repeater {
                model: root.rail.length > root.person ? root.rail[root.person].stories.length : 0
                delegate: Rectangle {
                    required property int index
                    width: (parent.width - 4 * (Math.max(1, root.rail[root.person].stories.length) - 1))
                           / Math.max(1, root.rail[root.person].stories.length)
                    height: 3
                    radius: 1.5
                    color: Qt.rgba(1, 1, 1, 0.35)
                    Rectangle {
                        height: parent.height
                        radius: parent.radius
                        color: "white"
                        width: index < root.story ? parent.width
                             : index > root.story ? 0
                             : root.current && root.current.video
                               ? parent.width * video.position / Math.max(1, video.duration)
                               : parent.width * Math.min(1, root.elapsed / Math.max(1, root.current ? root.current.duration : 1))
                    }
                }
            }
        }
        RowLayout {
            anchors { left: parent.left; right: parent.right; top: parent.top
                      topMargin: Theme.s5; leftMargin: Theme.s3; rightMargin: Theme.s3 }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.rail.length > root.person ? root.rail[root.person].name : ""
                color: "white"
                font.bold: true
                font.pointSize: Theme.footnote
            }
            ToolButton {
                visible: video.visible
                text: root.muted ? qsTr("Unmute") : qsTr("Mute")
                contentItem: Icon { name: root.muted ? "volume-off" : "volume"; fallback: "♪"; size: 16; color: "white" }
                Accessible.name: text
                onClicked: root.muted = !root.muted
            }
            ToolButton {
                visible: root.own
                text: qsTr("End now")
                contentItem: Icon { name: "trash"; fallback: "✕"; size: 16; color: "white" }
                Accessible.name: qsTr("End this story now")
                onClicked: endIt.open()
            }
            ToolButton {
                text: qsTr("Close")
                contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: "white" }
                Accessible.name: qsTr("Close")
                onClicked: root.close()
            }
        }
        Text {
            anchors { left: parent.left; right: parent.right; bottom: bar.top; margins: Theme.s4 }
            visible: text.length > 0
            textFormat: Text.PlainText
            text: root.current ? root.current.caption : ""
            color: "white"
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.6)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pointSize: Theme.body
        }
        StoryAnswerBar {
            id: bar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s4 }
            answers: session.stories.answers
            storyId: root.current ? root.current.id : ""
            own: root.own
            views: root.current ? root.current.views : -1
            onViewersRequested: people.show(root.current.id, false)
            onReactionsRequested: people.show(root.current.id, true)
            onWritingEnded: stage.forceActiveFocus()
        }
        // "Reply sent", for a moment.
        Rectangle {
            id: word
            anchors.centerIn: parent
            visible: opacity > 0
            opacity: 0
            width: wordText.implicitWidth + 2 * Theme.s4
            height: wordText.implicitHeight + 2 * Theme.s2
            radius: height / 2
            color: Qt.rgba(0, 0, 0, 0.65)
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
            Text {
                id: wordText
                anchors.centerIn: parent
                textFormat: Text.PlainText
                color: "white"
                font.pointSize: Theme.footnote
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Timer { id: wordTime; interval: 1800; onTriggered: word.opacity = 0 }
            Connections {
                target: session.stories.answers
                function onNotice(text: string) {
                    wordText.text = text
                    word.opacity = 1
                    wordTime.restart()
                }
            }
        }
        StoryAnswersDialog {
            id: people
            answers: session.stories.answers
            onPersonRequested: (id) => { people.close(); root.close(); session.openProfile(id) }
        }
        Dialog {
            id: endIt
            parent: Overlay.overlay
            anchors.centerIn: parent
            modal: true
            width: 320
            title: qsTr("End this story?")
            standardButtons: Dialog.Yes | Dialog.Cancel
            Component.onCompleted: endIt.standardButton(Dialog.Yes).text = qsTr("End now")
            contentItem: Text {
                text: qsTr("It goes away for everybody, now rather than tomorrow.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.label
                font.pointSize: Theme.footnote
            }
            onAccepted: { session.stories.remove(root.current.id); root.close() }
        }
        TapHandler {
            onTapped: (point) => {
                // Between two buttons is not "next".
                if (point.position.y >= bar.y) return
                if (bar.busy) { stage.forceActiveFocus(); return }
                point.position.x < width / 3 ? root.previous() : root.next()
            }
            onLongPressed: root.paused = true
            onPressedChanged: if (!pressed) root.paused = false
        }
    }
}
