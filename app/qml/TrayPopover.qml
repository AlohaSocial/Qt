// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G66 — 09 §4, the popover the tray (or menu bar) icon opens: a real panel,
// not a menu. As the Apple Mac app's menu bar extra has it — "Activities"
// with New Post, the newest activities (the same model and row as the main
// window's), a field that opens the composer, and "All Activities" /
// "Direct messages" at the foot. It closes when it loses focus.
Window {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    required property var app
    required property var presence
    required property var notes

    signal openStatus(string id)
    signal openProfile(string id)
    signal openEvent(string kind, var event)
    signal showActivities()
    signal showMessages()
    signal compose()

    width: 380
    height: 560
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: qsTr("Aloha Social")

    function toggle() {
        if (root.visible) {
            root.hide()
            return
        }
        // Measure the actual content, then select the native screen before
        // applying the bounded logical geometry (which may have another DPI).
        root.width = 380
        panel.contentY = 0
        root.presence.preparePopover(root, root.width, Math.ceil(Math.min(560, content.implicitHeight)))
        root.show()
        root.raise()
        root.requestActivate()
    }

    onActiveChanged: if (!root.active && root.visible) root.hide()

    Shortcut {
        sequence: "Esc"
        onActivated: root.hide()
    }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Theme.background
        border.width: 1
        border.color: Theme.separator
        clip: true

        Flickable {
            id: panel
            anchors.fill: parent
            contentWidth: width
            contentHeight: content.implicitHeight
            clip: true
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }

            ColumnLayout {
                id: content
                width: panel.width
                spacing: 0

                // Header: whose activities, and New Post.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s3
                    spacing: Theme.s2
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            text: qsTr("Activities")
                            color: Theme.label
                            font.pointSize: Theme.body
                            font.weight: Font.Bold
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: root.app.signedIn
                            textFormat: Text.PlainText
                            text: root.notes.unread > 0
                                  ? qsTr("%n unread", "", root.notes.unread) + " · " + root.app.handle
                                  : root.app.handle
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            elide: Text.ElideRight
                        }
                    }
                    ToolButton {
                        text: qsTr("New Post")
                        enabled: root.app.signedIn
                        font.pointSize: Theme.caption
                        onClicked: { root.hide(); root.compose() }
                    }
                }

                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }

                // The newest six, as Apple's panel shows them.
                ListView {
                    id: list
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, 360)
                    visible: root.app.signedIn && list.count > 0
                    clip: true
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    model: root.notes
                    // Six rows, however many the list holds.
                    cacheBuffer: 0
                    delegate: NotificationRow {
                        required property int index
                        width: list.width
                        visible: index < 6
                        height: index < 6 ? implicitHeight : 0
                        compact: true
                        onOpenStatus: (id) => { root.hide(); root.openStatus(id) }
                        onOpenProfile: (id) => { root.hide(); root.openProfile(id) }
                        onOpenEvent: (kind, event) => { root.hide(); root.openEvent(kind, event) }
                        onRequestAnswered: (id, accept) => accept ? root.app.acceptFollowRequest(id)
                                                                  : root.app.rejectFollowRequest(id)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s4
                    visible: !root.app.signedIn || list.count === 0
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
                    text: root.app.signedIn ? qsTr("Nothing new.")
                                           : qsTr("Sign in to see your activities.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }

                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }

                // Apple's quick post field: the full composer opens on focus.
                TextField {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s3
                    visible: root.app.signedIn
                    Accessible.name: placeholderText
                    placeholderText: qsTr("What's happening?")
                    font.pointSize: Theme.footnote
                    onActiveFocusChanged: if (activeFocus) {
                        focus = false
                        root.hide()
                        root.compose()
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s3
                    Layout.rightMargin: Theme.s3
                    visible: root.presence.paused
                    textFormat: Text.PlainText
                    text: root.presence.pausedText
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }

                // The foot: quiet links, then a menu for the rest (on macOS the
                // icon has no right-click menu of its own).
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s2
                    spacing: 0
                    ToolButton {
                        text: qsTr("All Activities")
                        enabled: root.app.signedIn
                        font.pointSize: Theme.caption
                        onClicked: { root.hide(); root.showActivities() }
                    }
                    ToolButton {
                        text: qsTr("Direct messages")
                        enabled: root.app.signedIn
                        font.pointSize: Theme.caption
                        onClicked: { root.hide(); root.showMessages() }
                    }
                    Item { Layout.fillWidth: true }
                    ToolButton {
                        id: moreButton
                        text: "⋯"
                        contentItem: Icon { name: "more"; fallback: "⋯"; size: 16; color: Theme.label }
                        font.pointSize: Theme.caption
                        Accessible.name: qsTr("More")
                        onClicked: moreMenu.popup(moreButton, 0, moreButton.height)
                    }
                }
            }
        }

        Menu {
            id: moreMenu
            MenuItem {
                text: root.presence.focusMode ? qsTr("Turn off Focus mode") : qsTr("Turn on Focus mode")
                onTriggered: root.presence.focusMode = !root.presence.focusMode
            }
            MenuItem {
                text: root.presence.paused ? qsTr("Resume notifications")
                                           : qsTr("Pause notifications for an hour")
                enabled: root.app.signedIn || root.presence.paused
                onTriggered: root.presence.paused ? root.presence.resumeNotifications()
                                                  : root.presence.pauseForAnHour()
            }
            MenuSeparator {}
            MenuItem {
                text: qsTr("Quit Aloha Social")
                onTriggered: Qt.quit()
            }
        }
    }
}
