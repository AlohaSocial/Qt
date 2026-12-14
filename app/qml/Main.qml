// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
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
    /// View → Toggle Sidebar.
    property bool sidebarHidden: false
    // The context properties, held once as typed members of the window.
    readonly property var app: session
    readonly property var actions: appMenu

    // 05 §9 — the menu bar. Native on macOS; drawn here on Windows and
    // Linux from the same table, with the same ids and enabled states.
    menuBar: MenuBar {
        id: inWindowMenu
        visible: !window.actions.native

        Component { id: inWindowMenuComponent; Menu {} }
        Component { id: inWindowSeparatorComponent; MenuSeparator {} }
        Component {
            id: inWindowActionComponent
            Action {
                id: menuAction
                property string actionId: ""
                enabled: window.actions.revision >= 0 && window.actions.isEnabled(menuAction.actionId)
                onTriggered: window.actions.trigger(menuAction.actionId)
            }
        }

        Component.onCompleted: {
            if (window.actions.native) {
                return
            }
            for (const name of window.actions.menus) {
                const menu = inWindowMenuComponent.createObject(inWindowMenu, { title: name })
                for (const entry of window.actions.entries(name)) {
                    if (entry.separator) {
                        menu.addItem(inWindowSeparatorComponent.createObject(null))
                    }
                    menu.addAction(inWindowActionComponent.createObject(menu, {
                        actionId: entry.id, text: entry.title, shortcut: entry.shortcut }))
                }
                inWindowMenu.addMenu(menu)
            }
        }
    }

    // 05 §1 — the detail column shows the most recently opened of a thread,
    // a profile and a saved feed; the others wait underneath. Back (and
    // Escape) closes the one on top and shows the one below — so a post
    // opened from a profile appears over it, and closing it returns there.
    property var detailStack: []
    readonly property string detailTop:
        detailStack.length > 0 ? detailStack[detailStack.length - 1] : ""
    property string shownThread: ""

    function setDetailOpen(kind, open) {
        const rest = window.detailStack.filter((k) => k !== kind)
        window.detailStack = open ? rest.concat([kind]) : rest
    }
    function goBack() {
        if (window.detailTop === "thread") {
            window.app.closeThread()
        } else if (window.detailTop === "profile") {
            if (window.app.profile.peopleOpen) {
                window.app.profile.closePeople()
            } else {
                window.app.profile.close()
            }
        } else if (window.detailTop === "saved") {
            window.app.saved.close()
        }
    }
    Connections {
        target: threadModel
        function onCountChanged() {
            const id = threadModel.focusedStatusId
            if (id !== window.shownThread) {
                window.shownThread = id
                window.setDetailOpen("thread", id.length > 0)
            }
        }
    }
    Connections {
        target: window.app.profile
        function onOpened() { window.setDetailOpen("profile", true) }
        function onChanged() {
            if (!window.app.profile.open) window.setDetailOpen("profile", false)
        }
    }
    Connections {
        target: window.app.saved
        function onOpened() { window.setDetailOpen("saved", true) }
        function onStateChanged() {
            if (!window.app.saved.open) window.setDetailOpen("saved", false)
        }
    }

    /// Whatever the menu bar asked for that the session did not handle (it
    /// does the Post menu and My Profile; main.cpp does editing, the window
    /// and quitting).
    function runAction(id) {
        if (window.app.performAction(id)) {
            return
        }
        switch (id) {
        case "file.newPost":      if (window.app.signedIn) composerWindow.open(); break
        case "file.openLink":     openLinkDialog.open(); break
        case "edit.find":         sidebar.currentMode = sidebar.searchMode; break
        case "app.settings":      settingsWindow.open(); break
        case "view.home":         sidebar.currentMode = sidebar.homeMode; break
        case "view.notifications":
            if (window.app.signedIn) sidebar.currentMode = sidebar.notificationsMode
            break
        case "view.photos":       sidebar.currentMode = 2; break
        case "view.video":        sidebar.currentMode = 3; break
        case "view.shorts":       sidebar.currentMode = 4; break
        case "view.audio":        sidebar.currentMode = 5; break
        case "view.refresh":      window.refreshCurrentMode(); break
        case "view.sidebar":      window.sidebarHidden = !window.sidebarHidden; break
        case "view.back":         window.goBack(); break
        case "account.signOut":   signOutConfirm.open(); break
        }
    }

    /// Refresh means the list on screen, not always Home.
    function refreshCurrentMode() {
        const m = sidebar.currentMode
        if (m === sidebar.homeMode) {
            window.app.refresh()
        } else if (m === sidebar.notificationsMode) {
            window.app.refreshNotifications()
        } else if (m === sidebar.messagesMode) {
            window.app.conversations.refresh()
        } else if (m === sidebar.listsMode) {
            window.app.lists.refresh()
        } else if (window.feedForMode(m)) {
            window.feedForMode(m).refresh()
        }
    }

    Connections {
        target: window.actions
        function onTriggered(actionId) { window.runAction(actionId) }
    }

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
        return m === 2 ? window.app.photos
             : m === 3 ? window.app.video
             : m === 4 ? window.app.shorts
             : m === 5 ? window.app.audio : null
    }

    function ensureModeLoaded() {
        const m = sidebar.currentMode
        if (!window.app.connected || window.visitedModes[m]) {
            return
        }
        if (m === 1) {
            window.visitedModes[m] = true
            window.app.refreshNotifications()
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
        target: window.app
        function onTranslationFailed(statusId, reason) { toast.show(reason) }
        function onToast(message) { toast.show(message) }
        // A reply set up from any list, or from the Post menu.
        function onComposeRequested() { composerWindow.open() }
        function onBoostConfirmationRequested(statusId, authorName) {
            boostConfirm.statusId = statusId
            boostConfirm.authorName = authorName
            boostConfirm.open()
        }
        // G31 — deleting, blocking and muting federate and cannot be taken
        // back, so the session asks the shell to ask the person first.
        function onDeleteConfirmationRequested(statusId) {
            deleteConfirm.statusId = statusId
            deleteConfirm.open()
        }
        function onModerationConfirmationRequested(kind, accountId, name) {
            moderationConfirm.kind = kind
            moderationConfirm.accountId = accountId
            moderationConfirm.name = name
            moderationConfirm.open()
        }
        function onEditHistoryRequested() { editHistoryDialog.open() }
        function onInteractionsRequested() {
            if (!interactionsDialog.opened) interactionsDialog.open()
        }
    }

    // G31 — the web app's words.
    Dialog {
        id: deleteConfirm
        property string statusId: ""
        anchors.centerIn: parent
        width: 420
        modal: true
        title: qsTr("Delete this post?")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Delete")
        onAccepted: window.app.deleteStatus(deleteConfirm.statusId)
        Text {
            width: deleteConfirm.availableWidth
            text: qsTr("The post is removed from this server and a deletion is sent to "
                       + "every server that received it. This cannot be undone.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    Dialog {
        id: moderationConfirm
        property string kind: "block"
        property string accountId: ""
        property string name: ""
        readonly property bool blocking: moderationConfirm.kind === "block"
        anchors.centerIn: parent
        width: 420
        modal: true
        title: moderationConfirm.blocking ? qsTr("Block %1?").arg(moderationConfirm.name)
                                          : qsTr("Mute %1?").arg(moderationConfirm.name)
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAboutToShow: standardButton(Dialog.Ok).text =
            moderationConfirm.blocking ? qsTr("Block") : qsTr("Mute")
        onAccepted: moderationConfirm.blocking
                    ? window.app.blockAccount(moderationConfirm.accountId)
                    : window.app.muteAccount(moderationConfirm.accountId)
        Text {
            width: moderationConfirm.availableWidth
            text: moderationConfirm.blocking
                  ? qsTr("They won't be able to follow you or see your posts, and you "
                         + "won't see theirs.")
                  : qsTr("You won't see their posts. They won't be told.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // G37, G38 — over the window, closed with Escape or Close.
    EditHistoryDialog {
        id: editHistoryDialog
        app: window.app
        anchors.centerIn: parent
        width: Math.min(560, window.width - Theme.s6)
        height: Math.min(620, window.height - Theme.s6)
    }
    InteractionsDialog {
        id: interactionsDialog
        app: window.app
        anchors.centerIn: parent
        width: Math.min(440, window.width - Theme.s6)
        height: Math.min(560, window.height - Theme.s6)
    }

    // 09 §6 — File → Open Link…: a post or a profile on any server, opened
    // here through the reader's own server. Never a browser: that is what
    // the browser's own address bar is for.
    Dialog {
        id: openLinkDialog
        property string error: ""
        anchors.centerIn: parent
        width: 460
        modal: true
        title: qsTr("Open Link")
        onOpened: {
            openLinkDialog.error = ""
            addressField.text = ""
            addressField.forceActiveFocus()
        }
        function go() {
            openLinkDialog.error = ""
            window.app.openAddress(addressField.text)
        }
        Connections {
            target: window.app
            function onAddressOpened() { openLinkDialog.close() }
            function onAddressFailed(message) { openLinkDialog.error = message }
        }
        ColumnLayout {
            width: openLinkDialog.availableWidth
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                text: qsTr("Paste the address of a post or a profile on any server, "
                           + "or a handle such as @name@server.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            TextField {
                id: addressField
                Layout.fillWidth: true
                placeholderText: "https://mastodon.social/@…"
                Accessible.name: qsTr("Address")
                selectByMouse: true
                onAccepted: openLinkDialog.go()
            }
            Text {
                Layout.fillWidth: true
                visible: openLinkDialog.error.length > 0
                text: openLinkDialog.error
                color: Theme.destructive
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }
        footer: DialogButtonBox {
            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: window.app.openingAddress ? qsTr("Opening…") : qsTr("Open")
                enabled: addressField.text.trim().length > 0 && !window.app.openingAddress
                // Not the accept role: the dialog stays open until the
                // address is found, and says so when it is not.
                DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
                onClicked: openLinkDialog.go()
            }
        }
    }

    // 03 §4 — signing out removes the account and what it saved from this
    // computer and revokes its sign-in on the server; the posts stay there.
    Dialog {
        id: signOutConfirm
        anchors.centerIn: parent
        width: 400
        modal: true
        title: qsTr("Sign out of %1?").arg(window.app.handle)
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Sign out")
        onAccepted: window.app.signOut()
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
        onAccepted: window.app.confirmBoost(boostConfirm.statusId)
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
        target: window.app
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
        clock: window.app.breakReminder
    }
    Binding {
        target: window.app.breakReminder
        property: "windowVisible"
        value: window.visible && window.visibility !== Window.Minimized
    }
    Binding {
        target: window.app.breakReminder
        property: "held"
        value: composerWindow.visible || reportSheet.visible || window.app.signingIn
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

    // New Post, Refresh, Find, Settings and the mode keys are the menu
    // bar's (05 §9): one owner per key, or neither fires.
    Shortcut {
        // Escape closes whatever is on top of the detail column, innermost
        // first, rather than closing everything at once. The break reminder
        // owns Escape while it shows; two enabled shortcuts on one key are
        // ambiguous and neither fires.
        sequence: "Esc"
        enabled: !window.app.breakReminder.showing
        onActivated: window.goBack()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            Layout.preferredWidth: 216
            Layout.fillHeight: true
            visible: window.medium && !window.sidebarHidden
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
                        text: window.app.connected && sidebar.currentMode === 0
                              ? window.app.timelineName
                              : sidebar.modes[sidebar.currentMode].name
                        color: Theme.label
                        font.pointSize: Theme.title3
                        font.weight: Font.Bold
                    }
                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("New post")
                        enabled: window.app.signedIn
                        onClicked: composerWindow.open()
                        ToolTip.text: qsTr("Sign in to post")
                        ToolTip.visible: hovered && !window.app.signedIn
                    }

                    Text {
                        // 05 §11 — disconnected is distinct from offline, and
                        // a person who can see the difference will not report
                        // the second as the first.
                        text: window.app.connected ? window.app.serverName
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
                visible: window.app.sessionExpired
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
                        text: window.app.signingIn ? qsTr("Waiting…") : qsTr("Sign in again")
                        enabled: !window.app.signingIn
                        flat: true
                        onClicked: window.app.signIn()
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
                    onOpenStatus: (id) => window.app.openThread(id)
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
                    feed: window.app.photos
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 3
                visible: active
                sourceComponent: VideoMode {
                    feed: window.app.video
                    onOpenStatus: (id) => window.app.openThread(id)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 4
                visible: active
                sourceComponent: ShortsMode {
                    feed: window.app.shorts
                    onOpenStatus: (id) => window.app.openThread(id)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 5
                visible: active
                sourceComponent: AudioMode {
                    feed: window.app.audio
                    onOpenStatus: (id) => window.app.openThread(id)
                }
            }

            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.searchMode
                visible: active
                sourceComponent: SearchPane {
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenProfile: (id) => window.app.openProfile(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.messagesMode
                visible: active
                sourceComponent: ConversationsPane {
                    onOpenStatus: (id) => window.app.openThread(id)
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
                    onOpenList: (id, title) => window.app.saved.showList(id, title)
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
                    if (!window.app.connected || count === 0) {
                        return
                    }
                    // Triggered ten rows from the end, one request in flight
                    // at a time (the controller drops re-entrant calls).
                    if (indexAt(contentX, contentY + height) >= count - 10) {
                        window.app.loadOlder()
                    }
                }

                // The row wires its own post actions; see StatusRow.
                delegate: StatusRow {
                    onOpenRequested:  (id) => window.app.openThread(id)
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
            // A thread draws the same rows as a list now (G30), with a reply
            // field; it needs the room a profile has.
            Layout.preferredWidth: 380
            Layout.fillHeight: true
            visible: window.wide || window.detailTop === "profile"
                     || window.detailTop === "saved"
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 1
                color: Theme.separator
            }
            // 05 §1 — the detail column holds one of three things, the
            // most recently opened on top, because a thread and a profile
            // side by side in 320 px is neither.
            ThreadPane {
                anchors.fill: parent
                visible: window.detailTop === "thread" || window.detailTop === ""
                onMediaRequested: (a, i, who) => mediaViewer.show(a, i, who)
            }
            ProfilePane {
                anchors.fill: parent
                visible: window.detailTop === "profile"
                onOpenStatus: (id) => window.app.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }
            SavedFeedPane {
                anchors.fill: parent
                visible: window.detailTop === "saved"
                onOpenStatus: (id) => window.app.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }
        }
    }
}
