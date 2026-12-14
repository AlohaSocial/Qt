// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §1 — every window is a three-column split: sidebar, content, detail.
// There is no compact variant; a window narrower than the threshold collapses
// the detail column, and narrower still hides the sidebar.
ApplicationWindow {
    id: window
    width: 1180
    height: 820
    minimumWidth: 480
    minimumHeight: 420
    // Shown from main.cpp after the chrome is applied — see below.
    visible: false
    title: qsTr("Aloha Social")
    color: Theme.background

    readonly property bool wide:   width >= 1000
    readonly property bool medium: width >= 700

    Component.onCompleted: {
        if (typeof startupMode !== "undefined" && startupMode > 0) {
            sidebar.currentMode = startupMode
        }
    }

    ComposerWindow { id: composerWindow; visible: false }
    SettingsWindow { id: settingsWindow; visible: false }
    // 11 §2 — one report sheet for the whole window, driven by the
    // controller's own open state rather than by whoever opened it.
    ReportSheet { id: reportSheet }

    // 06 §8 — one viewer, over everything, opened from any mode.
    MediaViewer { id: mediaViewer; z: 100 }

    // A mode fetches the first time it is *shown with a server attached*,
    // rather than on connect — opening the app should not fan out five
    // requests nobody asked for. Both the mode changing and the connection
    // arriving can be the moment that becomes true, so both are watched.
    property var visitedModes: ({})

    function feedForMode(m) {
        return m === 2 ? session.photos
             : m === 3 ? session.video
             : m === 4 ? session.shorts
             : m === 5 ? session.audio : null
    }

    function ensureModeLoaded() {
        const m = sidebar.currentMode
        if (!session.connected || window.visitedModes[m]) {
            return
        }
        if (m === 1) {
            window.visitedModes[m] = true
            session.refreshNotifications()
            return
        }
        const feed = window.feedForMode(m)
        if (feed) {
            window.visitedModes[m] = true
            feed.refresh()
        }
    }

    Connections {
        target: sidebar
        function onCurrentModeChanged() { window.ensureModeLoaded() }
    }

    // 10 §4 — the session replaces a translated body in place in every
    // list showing the post; only a failure needs saying here.
    Connections {
        target: session
        function onTranslationFailed(statusId, reason) { toast.show(reason) }
        function onToast(message) { toast.show(message) }
        // A reply set up from any list, or from the Post menu.
        function onComposeRequested() { composerWindow.open() }
        function onBoostConfirmationRequested(statusId, authorName) {
            boostConfirm.statusId = statusId
            boostConfirm.authorName = authorName
            boostConfirm.open()
        }
    }

    // 03 §4 — signing out removes the account and what it saved from this
    // computer and revokes its sign-in on the server; the posts stay there.
    Dialog {
        id: signOutConfirm
        anchors.centerIn: parent
        width: 400
        modal: true
        title: qsTr("Sign out of %1?").arg(session.handle)
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Sign out")
        onAccepted: session.signOut()
        Text {
            width: signOutConfirm.availableWidth
            text: qsTr("This removes the account from this computer. Your posts stay "
                       + "on the server.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // Settings → Reading → Ask before boosting.
    Dialog {
        id: boostConfirm
        property string statusId: ""
        property string authorName: ""
        anchors.centerIn: parent
        width: 380
        modal: true
        title: qsTr("Boost this post?")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Boost")
        onAccepted: session.confirmBoost(boostConfirm.statusId)
        Text {
            width: boostConfirm.availableWidth
            text: boostConfirm.authorName.length > 0
                  ? qsTr("Everyone who follows you will see %1's post.")
                        .arg(boostConfirm.authorName)
                  : qsTr("Everyone who follows you will see this post.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // 05 §11 — a transient message needs somewhere to land that is not a
    // modal dialog and not the status line, which is already saying
    // something else.
    Rectangle {
        id: toast
        z: 200
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter
                  bottomMargin: Theme.s5 }
        width: Math.min(toastText.implicitWidth + Theme.s5, window.width - Theme.s6)
        height: toastText.implicitHeight + Theme.s3 * 2
        radius: 8
        color: Theme.dark ? "#3a3330" : "#2b2320"
        opacity: 0
        visible: opacity > 0

        function show(message) {
            toastText.text = message
            toast.opacity = 1
            hideTimer.restart()
        }

        Text {
            id: toastText
            anchors.centerIn: parent
            width: toast.width - Theme.s5
            color: "#f6efea"
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }

        Timer {
            id: hideTimer
            interval: 4000
            onTriggered: toast.opacity = 0
        }
        Behavior on opacity {
            enabled: !Theme.reduceMotion
            NumberAnimation { duration: Theme.med }
        }
        TapHandler { onTapped: toast.opacity = 0 }
    }
    Connections {
        target: session
        function onStateChanged() { window.ensureModeLoaded() }
    }

    // 05 §12 — the break reminder, over everything in this window including
    // the media viewer. The composer is its own window and is never covered:
    // while it (or the report sheet, or a sign-in) is open the reminder
    // waits, so a draft is never in its way.
    BreakReminder {
        id: breakReminder
        z: 300
        anchors.fill: parent
        clock: session.breakReminder
    }
    Binding {
        target: session.breakReminder
        property: "windowVisible"
        value: window.visible && window.visibility !== Window.Minimized
    }
    Binding {
        target: session.breakReminder
        property: "held"
        value: composerWindow.visible || reportSheet.visible || session.signingIn
    }

    Connections {
        target: timelineModel
        enabled: typeof startupOpenMedia !== "undefined" && startupOpenMedia
        property bool done: false
        function onCountChanged() {
            if (done || timelineModel.count === 0) {
                return
            }
            // Find the first row that actually has media to show.
            for (let i = 0; i < Math.min(20, timelineModel.count); ++i) {
                const a = timelineModel.attachmentsAt(i)
                if (a.length > 0) {
                    done = true
                    mediaViewer.show(a, 0, timelineModel.authorNameAt(i))
                    return
                }
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: if (session.signedIn) composerWindow.open()
    }
    Shortcut {
        sequence: "Ctrl+R"
        onActivated: session.refresh()
    }
    Shortcut {
        sequences: [StandardKey.Preferences, "Ctrl+,"]
        onActivated: settingsWindow.open()
    }
    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: sidebar.currentMode = sidebar.searchMode
    }
    Shortcut {
        // Escape closes whatever is on top of the detail column, innermost
        // first, rather than closing everything at once. The break reminder
        // owns Escape while it shows; two enabled shortcuts on one key are
        // ambiguous and neither fires.
        sequence: "Esc"
        enabled: !session.breakReminder.showing
        onActivated: {
            if (session.profile.peopleOpen) {
                session.profile.closePeople()
            } else if (session.profile.open) {
                session.profile.close()
            } else if (session.saved.open) {
                session.saved.close()
            } else {
                session.closeThread()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            Layout.preferredWidth: 216
            Layout.fillHeight: true
            visible: window.medium
            onSearchRequested: sidebar.currentMode = sidebar.searchMode
            onSettingsRequested: settingsWindow.open()
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 1
                color: Theme.separator
            }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Toolbar. On macOS this merges into the unified title bar; the
            // three chromes differ here and nowhere below — 05 §2.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: chrome.toolbarHeight
                color: Theme.background
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: sidebar.visible ? Theme.s4
                                                    : chrome.titleBarInset + Theme.s4
                        rightMargin: Theme.s4
                        topMargin: chrome.contentUnderTitleBar ? Theme.s2 : 0
                    }
                    spacing: Theme.s3
                    Text {
                        text: session.connected && sidebar.currentMode === 0
                              ? session.timelineName
                              : sidebar.modes[sidebar.currentMode].name
                        color: Theme.label
                        font.pointSize: Theme.title3
                        font.weight: Font.Bold
                    }
                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("New Post")
                        enabled: session.signedIn
                        onClicked: composerWindow.open()
                        ToolTip.text: qsTr("Sign in to post")
                        ToolTip.visible: hovered && !session.signedIn
                    }

                    Text {
                        // 05 §11 — disconnected is distinct from offline, and
                        // a person who can see the difference will not report
                        // the second as the first.
                        text: session.connected ? session.serverName
                                                : qsTr("Sample data — not connected")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                }
            }

            // 03 §5 — a sign-in the server no longer accepts. The account,
            // its posts and its cache are all still here; only signing in
            // again is needed.
            Rectangle {
                Layout.fillWidth: true
                visible: session.sessionExpired
                implicitHeight: expiredRow.implicitHeight + Theme.s3 * 2
                color: Theme.accentMuted
                Accessible.role: Accessible.AlertMessage
                Accessible.name: qsTr("Your sign-in has expired")
                RowLayout {
                    id: expiredRow
                    anchors { fill: parent; margins: Theme.s3
                              leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    spacing: Theme.s3
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Your sign-in has expired")
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Your posts are still here. Sign in again to refresh.")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                            wrapMode: Text.Wrap
                        }
                    }
                    Button {
                        text: session.signingIn ? qsTr("Waiting…") : qsTr("Sign in again")
                        enabled: !session.signingIn
                        flat: true
                        onClicked: session.signIn()
                        Accessible.description: qsTr("Opens your server's sign-in page")
                    }
                }
            }

            ConnectBar {
                Layout.fillWidth: true
                visible: sidebar.currentMode === 0
                onSignOutRequested: signOutConfirm.open()
            }

            // 06 §1 — each mode is a distinct destination rather than a
            // filter bolted onto one list. Only Home and Notifications are
            // built; the rest announce themselves honestly.
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 1
                visible: active
                sourceComponent: NotificationPane {
                    onOpenStatus: (id) => session.openThread(id)
                }
            }

            // 06 §1 — six modes, each a distinct destination with its own
            // timeline key, cache, layout and gestures. Loaders so an
            // unvisited mode costs nothing.
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 2
                visible: active
                sourceComponent: PhotosMode {
                    feed: session.photos
                    onOpenStatus: (id) => session.openThread(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 3
                visible: active
                sourceComponent: VideoMode {
                    feed: session.video
                    onOpenStatus: (id) => session.openThread(id)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 4
                visible: active
                sourceComponent: ShortsMode {
                    feed: session.shorts
                    onOpenStatus: (id) => session.openThread(id)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 5
                visible: active
                sourceComponent: AudioMode {
                    feed: session.audio
                    onOpenStatus: (id) => session.openThread(id)
                }
            }

            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.searchMode
                visible: active
                sourceComponent: SearchPane {
                    onOpenStatus: (id) => session.openThread(id)
                    onOpenProfile: (id) => session.openProfile(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.messagesMode
                visible: active
                sourceComponent: ConversationsPane {
                    onOpenStatus: (id) => session.openThread(id)
                    onReplyTo: (handles) => {
                        composer.reset()
                        composer.visibility = "direct"
                        composer.body = handles + " "
                        composerWindow.open()
                    }
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.listsMode
                visible: active
                sourceComponent: ListsPane {
                    onOpenList: (id, title) => session.saved.showList(id, title)
                }
            }

            ListView {
                id: timeline
                visible: sidebar.currentMode === 0
                Layout.fillWidth: true
                Layout.fillHeight: sidebar.currentMode === 0
                Layout.preferredHeight: sidebar.currentMode === 0 ? -1 : 0
                clip: true
                model: timelineModel
                // 05 §4 — reuseItems, and a cacheBuffer of roughly two screens.
                reuseItems: true
                cacheBuffer: height * 2
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                onContentYChanged: {
                    if (!session.connected || count === 0) {
                        return
                    }
                    // Triggered ten rows from the end, one request in flight
                    // at a time (the controller drops re-entrant calls).
                    if (indexAt(contentX, contentY + height) >= count - 10) {
                        session.loadOlder()
                    }
                }

                // The row wires its own post actions; see StatusRow.
                delegate: StatusRow {
                    onOpenRequested:  (id) => session.openThread(id)
                    onMediaRequested: (a, i, who) => mediaViewer.show(a, i, who)
                }

                // 05 §11 — every list has three non-default states and each
                // is designed, not a spinner.
                Text {
                    anchors.centerIn: parent
                    visible: timeline.count === 0
                    text: qsTr("Nothing here yet")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.body
                }
            }
        }
        }

        // The detail column: the selected status's thread, a profile, or the
        // media viewer.
        Rectangle {
            Layout.preferredWidth: session.profile.open || session.saved.open
                                   ? 380 : 320
            Layout.fillHeight: true
            visible: window.wide || session.profile.open || session.saved.open
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 1
                color: Theme.separator
            }
            // 05 §1 — the detail column holds one of three things. A
            // profile or a saved feed takes it over while open, because a
            // thread and a profile side by side in 320 px is neither.
            ThreadPane {
                anchors.fill: parent
                visible: !session.profile.open && !session.saved.open
            }
            ProfilePane {
                anchors.fill: parent
                visible: session.profile.open
                onOpenStatus: (id) => session.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }
            SavedFeedPane {
                anchors.fill: parent
                visible: session.saved.open && !session.profile.open
                onOpenStatus: (id) => session.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }
        }
    }
}
