// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Aloha.Media
import "ListKeys.js" as ListKeys
import Qt.labs.qmlmodels

// 05 §1 — every window is a three-column split: sidebar, content, detail.
// Narrower than `wide`, what the detail column shows is pushed over the
// content instead, with a way back; narrower than `medium`, the sidebar is
// opened over the window by a button in the toolbar.
ApplicationWindow {
    id: window
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    width: 1180
    height: 820
    minimumWidth: 480
    minimumHeight: 420
    // Shown from main.cpp after the chrome is applied — see below.
    visible: false
    title: qsTr("Aloha Social")
    // A vibrant sidebar shows the material through the window; a header-bar
    // window (GNOME) rounds its own corners. Either way the window itself
    // must be clear and the columns paint their own grounds.
    color: window.look.vibrantSidebar || window.look.headerBar ? "transparent" : Theme.background

    readonly property bool wide:   width >= 1000
    readonly property bool medium: width >= 700
    /// The sidebar as a column of its own; else it opens over the window.
    readonly property bool sidebarDocked: window.medium && !window.sidebarHidden
    /// No room beside the content: a thread, a profile or a saved feed
    /// takes the content's place until it is closed.
    readonly property bool detailPushed: !window.wide && !window.showSignIn && window.detailTop !== ""
    /// Room for the system's window buttons, which lie over the window's
    /// start where it runs under the title bar and no sidebar is there (macOS).
    readonly property int startInset: !window.sidebarDocked && window.look.titleBarInset > 0
                                      && window.visibility !== Window.FullScreen ? 70 : 0
    // G26 — the pinned feeds as switcher choices, and the one showing.
    property string pinnedKey: ""
    readonly property var pinnedChoices: window.app.signedIn
        ? settings.pinnedFeeds.map((f, i) => ({ key: "pinned:" + i, name: f.title,
                                                description: qsTr("A feed you pinned") }))
        : []
    readonly property int extraColumnsWidth: (settings.showColumns && width >= 1280 ? 380 : 0)
                                           + (settings.showTrends && width >= 1500 ? 320 : 0)
    readonly property int readingMax: settings.readingWidth === "narrow" ? 560
                                    : settings.readingWidth === "wide" ? 100000 : 760
    /// View → Toggle Sidebar.
    property bool sidebarHidden: false
    // The context properties, held once as typed members of the window.
    readonly property var app: session
    readonly property var actions: appMenu
    /// Batch 4 — notifications, the tray, the badge, open at login.
    readonly property var presence: desktop
    readonly property var notes: notificationModel
    readonly property var posts: timelineModel
    readonly property var draft: composer
    /// The chrome bridge (05 §2), held once.
    readonly property var look: chrome
    /// G06 — nothing signed in and no server being read: the sign-in screen
    /// fills the content column.
    readonly property bool showSignIn: !window.app.hasAccount && !window.app.connected

    // 05 §9 — the menu bar. Native on macOS; drawn here on Windows and
    // Linux from the same table, with the same ids and enabled states.
    menuBar: MenuBar {
        id: inWindowMenu
        // GNOME has no menu bar: the main menu button carries it (05 §2).
        readonly property bool shown: !window.actions.native && !window.look.primaryMenu
        visible: inWindowMenu.shown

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
            // Only the one that shows: the shortcuts are its Actions' and
            // have one owner.
            if (!inWindowMenu.shown) {
                return
            }
            for (const name of window.actions.menus) {
                const menu = inWindowMenuComponent.createObject(inWindowMenu, { title: window.actions.menuTitle(name) })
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
    /// Shows a mode, wherever the request came from: what is pushed over
    /// the content, and the sidebar over the window, make way for it.
    function showMode(mode) {
        window.cancelPendingPlaceRestore()
        sidebar.currentMode = mode
        window.revealContent()
    }
    function revealContent() {
        sidebarSheet.close()
        if (!window.wide) window.closeDetail()
        Qt.callLater(window.focusContent)
    }
    /// The keyboard on the mode showing, so that its keys work at once.
    function focusContent() {
        if (window.showSignIn || window.detailPushed || mediaViewer.open) return
        if (timeline.visible) { timeline.forceActiveFocus(); return }
        if (pinnedPane.visible) { pinnedPane.focusList(); return }
        for (const child of modePanes.children) {
            if (child instanceof Loader && child.active && child.item) {
                if (child.item.focusContent) child.item.focusContent()
                else child.item.forceActiveFocus()
                return
            }
        }
    }
    onShowSignInChanged: Qt.callLater(window.focusContent)
    function closeDetail() {
        for (const kind of window.detailStack) {
            if (kind === "thread") window.app.closeThread()
            else if (kind === "profile") window.app.profile.close()
            else if (kind === "saved") window.app.saved.close()
        }
    }
    onDetailTopChanged: {
        sidebarSheet.close()
        if (window.detailTop === "") Qt.callLater(window.focusContent)
    }
    // The keyboard goes where the eye does: into what was pushed over the
    // content, and back to the list when it is closed.
    onDetailPushedChanged: {
        if (window.detailPushed) detailColumn.focusTop()
        else Qt.callLater(window.focusContent)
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
                if (window.placeRestored) settings.setPlace("thread", id)
            }
        }
        // A post that is not here yet is on its way, or could not be
        // loaded: both are said where the post would be.
        function onLoadingChanged() {
            const open = threadModel.loading || threadModel.error.length > 0
                         || threadModel.focusedStatusId.length > 0
            if (open !== window.detailStack.includes("thread")) window.setDetailOpen("thread", open)
        }
    }

    // G10 — where the reader was, per account (kept by the settings, under
    // the account): the mode, the open post and the top post of My Feed.
    // Written as they change, read back once the feed has arrived.
    property bool placeRestored: false
    /// An explicit navigation wins over the saved startup place, even if
    /// the first feed is empty or its response is still in flight. It also
    /// invalidates a restore already queued by onCountChanged.
    function cancelPendingPlaceRestore() {
        if (window.placeRestored) return
        window.placeRestored = true
        settings.setPlace("mode", sidebar.currentMode)
        settings.setPlace("thread", window.shownThread)
        // The saved anchor belongs to the old feed, not the user's choice.
        settings.setPlace("anchor", "")
    }
    function restorePlace() {
        if (window.placeRestored) return
        window.placeRestored = true
        if (!settings.restorePlace || typeof startupMode !== "undefined" && startupMode > 0) return
        const mode = Number(settings.place("mode") || 0)
        const thread = String(settings.place("thread") || "")
        const anchor = String(settings.place("anchor") || "")
        if (mode > 0 && mode < sidebar.modes.length && sidebar.shows(mode)) {
            sidebar.currentMode = mode
        }
        if (thread.length > 0) window.app.openThread(thread)
        const row = anchor.length > 0 ? timelineModel.indexOfStatus(anchor) : -1
        if (row > 0) {
            timeline.wasAtTop = false
            timeline.positionViewAtIndex(row, ListView.Beginning)
        }
    }
    Connections {
        target: timelineModel
        function onCountChanged() {
            if (!window.placeRestored && window.app.connected && timelineModel.rowCount() > 0)
                Qt.callLater(window.restorePlace)
        }
    }
    Connections {
        target: sidebar
        function onCurrentModeChanged() { if (window.placeRestored) settings.setPlace("mode", sidebar.currentMode) }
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
        case "help.shortcuts":    shortcutsSheet.open(); break
        case "help.palette":      palette.openPalette(); break
        case "help.aboutServer":  aboutServer.open(); break
        case "help.issue":        Qt.openUrlExternally(aboutApp.issueUrl); break
        case "app.about":         settingsWindow.openPage("about"); break
        case "file.drafts":       draftsWindow.section = "drafts"; draftsWindow.open(); break
        case "file.scheduled":    draftsWindow.section = "scheduled"; draftsWindow.open(); break
        case "edit.find":         window.showMode(sidebar.searchMode); break
        case "app.settings":      settingsWindow.open(); break
        case "view.notifications":
            if (window.app.signedIn) window.showMode(sidebar.notificationsMode)
            break
        // G83 — only a feed that is in the sidebar.
        case "view.home":
            if (window.app.actionEnabled(id)) window.showMode(sidebar.homeMode)
            break
        case "view.photos":
            if (window.app.actionEnabled(id)) window.showMode(2)
            break
        case "view.video":
            if (window.app.actionEnabled(id)) window.showMode(3)
            break
        case "view.shorts":
            if (window.app.actionEnabled(id)) window.showMode(4)
            break
        case "view.news":
            if (window.app.actionEnabled(id)) window.showMode(sidebar.newsMode)
            break
        case "view.audio":
            if (window.app.actionEnabled(id)) window.showMode(5)
            break
        case "view.refresh":      window.refreshCurrentMode(); break
        case "view.sidebar":      window.toggleSidebar(); break
        case "view.columns":      settings.showColumns = !settings.showColumns; break
        case "view.trends":       settings.showTrends = !settings.showTrends; break
        case "view.focus":        desktop.focusMode = !desktop.focusMode; break
        case "view.catchUp":      if (window.app.signedIn) {
                                      window.keepWindow(catchUpComponent.createObject(null))
                                  }
                                  break
        case "file.newWindow":    window.openFeedWindow(false); break
        case "window.mini":       window.openFeedWindow(true); break
        case "view.back":         window.goBack(); break
        case "account.signOut":   signOutConfirm.open(); break
        case "account.add":       window.app.addAccount(); break
        // G64 — the requests wait at the top of Activities, as on the web.
        case "account.requests":  window.showActivities(); break
        }
    }

    /// Activities, unfiltered, from the top: where a desktop notification,
    /// the tray and Follow Requests lead.
    function showActivities() {
        if (!window.app.signedIn) {
            return
        }
        if (window.notes.filter !== "All") {
            window.notes.filter = "All"
            window.app.refreshNotifications()
        }
        window.showMode(sidebar.notificationsMode)
    }
    /// A column of its own is hidden and shown; without room for one, it
    /// opens over the window.
    function toggleSidebar() {
        if (window.medium) window.sidebarHidden = !window.sidebarHidden
        else if (sidebarSheet.opened) sidebarSheet.close()
        else sidebarSheet.open()
    }

    function bringForward() {
        window.show()
        window.raise()
        window.requestActivate()
    }

    // G66 — closing hides the window where the app keeps running: always on
    // macOS, with "Close to tray" elsewhere. Otherwise closing quits.
    onClosing: (close) => {
        if (window.presence.keepRunningOnClose()) {
            close.accepted = false
            window.hide()
        } else {
            Qt.quit()
        }
    }

    Connections {
        target: window.presence
        function onShowWindowRequested() { window.bringForward() }
        function onActivitiesRequested() { window.showActivities() }
        function onEventRequested(kind) { window.openNotificationEvent(kind, ({})) }
        function onComposeRequested() { if (window.app.signedIn) composerWindow.open() }
        function onPopoverRequested() { trayPopover.toggle() }
        function onQuitRequested() { Qt.quit() }
        // macOS: the Dock icon, clicked with no window shown.
        function onReopenRequested() {
            if (!window.visible && !trayPopover.visible) window.bringForward()
        }
    }

    TrayPopover {
        id: trayPopover
        visible: false
        app: window.app
        presence: window.presence
        notes: window.notes
        onOpenStatus: (id) => { window.bringForward(); window.app.openThread(id) }
        onOpenProfile: (id) => { window.bringForward(); window.app.openProfile(id) }
        onOpenEvent: (kind, event) => { window.bringForward(); window.openNotificationEvent(kind, event) }
        onShowActivities: { window.bringForward(); window.showActivities() }
        onShowMessages: {
            window.bringForward()
            if (window.app.signedIn) window.showMode(sidebar.messagesMode)
        }
        onCompose: { window.bringForward(); composerWindow.open() }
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
        const start = typeof startupMode !== "undefined" ? startupMode : 0
        if (start > 0 && start < sidebar.modes.length) {
            sidebar.currentMode = start
        }
        // G83 — My Feed may be switched off; start on the first feed that
        // is not.
        if (!sidebar.shows(sidebar.currentMode)) {
            sidebar.currentMode = sidebar.firstFeed()
        }
        Qt.callLater(window.focusContent)
    }

    ComposerWindow { id: composerWindow; visible: false }
    AboutServer { id: aboutServer }
    MessageDialog {
        id: externalLinkDialog
        property string address: ""
        title: qsTr("Open in Another App?")
        text: qsTr("This link is not a web page. It opens in whichever app handles it.")
        informativeText: Theme.plain(externalLinkDialog.address)
        buttons: MessageDialog.Open | MessageDialog.Cancel
        onButtonClicked: (button) => {
            if (button === MessageDialog.Open) window.app.confirmExternalLink(externalLinkDialog.address)
        }
    }
    Component { id: threadWindowComponent; ThreadWindow {} }
    Component { id: feedWindowComponent; FeedWindow {} }
    Component { id: catchUpComponent; CatchUpWindow {} }
    PinnedFeedsEditor {
        id: pinnedEditor
        onChanged: window.pinnedKey = ""
    }
    // G77 — collections.
    CollectionsWindow {
        id: collectionsWindow
        visible: false
        onOpenCollection: (id, title) => { window.bringForward(); window.app.pages.openCollection(id, title, "") }
    }
    CollectionPicker { id: collectionPicker }
    ActAsPopup { id: actAsPopup }
    // G94 — the moderator's desk.
    ModerationWindow {
        id: moderationWindow
        visible: false
        onOpenStatus: (id) => { window.bringForward(); window.app.openThread(id) }
        onOpenProfile: (id) => { window.bringForward(); window.app.openProfile(id) }
    }
    // What only Nextcloud Social has: its windows, made as they are asked for.
    ServerPagesHost {
        id: serverPages
        onSettingsPageRequested: (page) => settingsWindow.openPage(page)
        onForwardRequested: window.bringForward()
        onWeekChanged: lookingBack.load()
    }
    function openFeedWindow(mini) {
        window.keepWindow(feedWindowComponent.createObject(null, { mini: mini }))
    }
    /// The windows opened beside this one: they have no parent, and the
    /// garbage collector may take what nothing refers to, open or not.
    property var besides: []
    function keepWindow(w) {
        if (!w) return
        window.besides = window.besides.concat([w])
        w.closing.connect(() => { window.besides = window.besides.filter((x) => x !== w) })
        w.mediaRequested.connect((a, i, who) => { window.bringForward(); mediaViewer.show(a, i, who) })
    }
    // G42 — the note when a post goes out.
    Connections {
        target: composer
        function onPosted() { Sounds.sent() }
    }
    // G39, G41 — the reader, share as image, Quick Look.
    ReaderView { id: reader; visible: false }
    ShareImage { id: shareImage }
    PeekPopup { id: peek }

    SettingsWindow {
        id: settingsWindow
        visible: false
        breakReminder: window.app.breakReminderPreference
        app: window.app
    }

    // G58 — over the window, from the reader's own profile.
    EditProfileDialog {
        id: editProfileDialog
        editor: window.app.profileEditor
        anchors.centerIn: parent
        width: Math.min(520, window.width - Theme.s6)
    }

    // G04, G06 — another account, or an expired one again, without leaving
    // the one showing until it has signed in.
    Dialog {
        id: signInDialog
        anchors.centerIn: parent
        width: Math.min(500, window.width - Theme.s6)
        height: Math.min(620, window.height - Theme.s6)
        modal: true
        padding: 0
        closePolicy: Popup.CloseOnEscape
        contentItem: SignInView {
            id: dialogSignIn
            flow: window.app.signInFlow
            pledge: window.app.pledge
            finder: window.app.serverFinder
        }
        footer: DialogButtonBox {
            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
        onOpened: dialogSignIn.focusField()
        // Closed without finishing: the browser's page, if out, is not waited
        // for any longer.
        onClosed: if (window.app.signInFlow.phase !== 0) window.app.signInFlow.cancel()
    }

    // An activity about no post: the sheet, the year, or the moderators' desk.
    NotificationEventDialog {
        id: notificationEvent
        app: window.app
        parent: Overlay.overlay
        anchors.centerIn: parent
    }
    function openNotificationEvent(kind, event) {
        if (kind === "year") window.app.pages.open("year")
        else if (kind === "report") window.app.showModeration()
        else notificationEvent.show(kind, event)
    }

    // A new account's first steps. Moving in lives with the Nextcloud settings.
    GettingStarted {
        id: gettingStarted
        guide: window.app.gettingStarted
        handle: window.app.handle
        parent: Overlay.overlay
        anchors.centerIn: parent
        onLookAroundRequested: window.showMode(sidebar.discoverMode)
        onMoveInRequested: settingsWindow.openPage("nextcloud")
        onBlueskyRequested: window.app.showBluesky()
    }

    // G04 — ⌃⌘1–9 on macOS, Ctrl+Shift+1–9 elsewhere: the account at that
    // place in the list (Settings → Accounts, the account menu).
    Instantiator {
        model: 9
        delegate: Shortcut {
            required property int index
            sequence: (Qt.platform.os === "osx" ? "Meta+Ctrl+" : "Ctrl+Shift+") + (index + 1)
            enabled: window.app.accounts.count > index && !window.app.breakReminder.showing
            onActivated: window.app.switchToAccountAt(index)
        }
    }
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
             : m === 5 ? window.app.audio
             : m === 9 ? window.app.news : null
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
        function onCurrentModeChanged() { window.app.selectPost(""); window.ensureModeLoaded() }
    }

    // 10 §4 — the session replaces a translated body in place in every
    // list showing the post; only a failure needs saying here.
    Connections {
        target: window.app
        function onTranslationFailed(statusId, reason) { toast.show(reason) }
        function onToast(message) { toast.show(message) }
        // A reply set up from any list, or from the Post menu.
        function onComposeRequested() { composerWindow.open() }
        // G08 — a second launch, an alohasocial:// link, a file opened.
        function onRaiseRequested() { window.bringForward() }
        // 05 §5 — a link another app would open: the whole address first.
        function onExternalLinkConfirmationRequested(address) {
            externalLinkDialog.address = address
            externalLinkDialog.open()
        }
        function onPeekRequested(id) { peek.peek(id) }
        function onShareImageRequested(id) { shareImage.openFor(id) }
        function onReaderRequested() { reader.openThread() }
        function onCollectionsRequested() { collectionsWindow.open() }
        function onBlueskyRequested() { window.app.pages.open("bluesky") }
        function onModerationRequested() { moderationWindow.open() }
        function onActAsRequested(id) { actAsPopup.openFor(id) }
        function onCollectionPickerRequested(id) { collectionPicker.openFor(id) }
        // G09 — a thread in a window of its own.
        function onThreadWindowRequested(id) {
            window.keepWindow(threadWindowComponent.createObject(null, { statusId: id }))
        }
        function onModeRequested(mode) {
            if (mode >= 0 && mode < sidebar.modes.length && sidebar.shows(mode)) window.showMode(mode)
        }
        function onSettingsRequested() { settingsWindow.open() }
        function onBoostConfirmationRequested(statusId, authorName) {
            boostConfirm.statusId = statusId
            boostConfirm.authorName = authorName
            boostConfirm.open()
        }
        // G31 — deleting, blocking and muting federate and cannot be taken
        // back, so the session asks the shell to ask the person first.
        function onFilterPostRequested(statusId) {
            filterPostDialog.statusId = statusId
            filterPostDialog.open()
        }
        function onListMembershipRequested(accountId, name) {
            listMembership.accountId = accountId
            listMembership.name = name
            window.app.lists.loadMembership(accountId)
            listMembership.open()
        }
        function onDetachConfirmationRequested(ownId, quotingId) {
            confirm.ask(qsTr("Remove your post from this quote?"),
                        qsTr("The quote stays, without your post in it. This can't be undone."),
                        qsTr("Remove"), () => window.app.detachQuote(ownId, quotingId))
        }
        function onRedraftConfirmationRequested(statusId) {
            redraftConfirm.statusId = statusId
            redraftConfirm.open()
        }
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
        function onSignInRequested() {
            if (!window.showSignIn && !signInDialog.opened) signInDialog.open()
        }
        // G04 — another account is showing: its modes load afresh when
        // visited, and a sign-in that brought it here is done.
        function onAccountSwitched() {
            window.visitedModes = {}
            window.ensureModeLoaded()
            if (signInDialog.opened) signInDialog.close()
            if (!window.app.signedIn && sidebar.modes[sidebar.currentMode].signedIn) {
                sidebar.currentMode = sidebar.firstFeed()
            }
        }
        function onInteractionsRequested() {
            if (!interactionsDialog.opened) interactionsDialog.open()
        }
    }
    // 11 §7 — once per version, in passing; Settings → About keeps it.
    Connections {
        target: updates
        function onFound(version) {
            toast.show(qsTr("Aloha Social %1 is available. See Settings → About.").arg(version))
        }
    }

    ConfirmDialog { id: confirm }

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

    // G45 — as Apple and Android ask it: likes and boosts go with the post.
    Dialog {
        id: redraftConfirm
        property string statusId: ""
        anchors.centerIn: parent
        width: 420
        modal: true
        title: qsTr("Delete and write again?")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Delete & redraft")
        onAccepted: window.app.redraftStatus(redraftConfirm.statusId)
        Text {
            width: redraftConfirm.availableWidth
            text: qsTr("The post is deleted and opens in the composer with its text and media. "
                       + "Its favorites, boosts and replies are not carried over.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // G79 — one post into a filter: an existing one, or a new one that
    // hides it everywhere.
    Dialog {
        id: filterPostDialog
        property string statusId: ""
        anchors.centerIn: parent
        width: 420
        modal: true
        title: qsTr("Filter this post")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Filter")
        onAccepted: {
            const filters = window.app.filters.filters
            const choice = filterChoice.currentIndex
            if (choice < filters.length) {
                window.app.filters.filterPost(filters[choice].id, filterPostDialog.statusId, "")
            } else {
                window.app.filters.filterPost("", filterPostDialog.statusId, newFilterTitle.text)
            }
        }
        ColumnLayout {
            width: filterPostDialog.availableWidth
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                text: qsTr("The post is hidden wherever the filter applies. Filters are "
                           + "kept on your server and apply in every app.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            ComboBox {
                id: filterChoice
                Accessible.name: qsTr("Filter")
                Layout.fillWidth: true
                model: window.app.filters.filters.map((f) => Theme.plain(f.title)).concat([qsTr("A new filter…")])
                currentIndex: 0
            }
            TextField {
                id: newFilterTitle
                Layout.fillWidth: true
                visible: filterChoice.currentIndex === window.app.filters.filters.length
                Accessible.name: placeholderText
                placeholderText: qsTr("Name of the new filter")
            }
        }
    }

    // G76 — which of the reader's lists someone is on.
    Dialog {
        id: listMembership
        property string accountId: ""
        property string name: ""
        anchors.centerIn: parent
        width: 380
        modal: true
        title: qsTr("Lists with %1").arg(Theme.plain(listMembership.name))
        standardButtons: Dialog.Close
        ColumnLayout {
            width: listMembership.availableWidth
            spacing: Theme.s1
            Text {
                visible: window.app.lists.count === 0
                text: qsTr("You have no lists yet. Make one under Lists.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
            }
            Repeater {
                model: window.app.lists
                delegate: CheckBox {
                    required property string listId
                    required property string title
                    Layout.fillWidth: true
                    text: Theme.plain(title)
                    checked: window.app.lists.membership.indexOf(listId) >= 0
                    onToggled: window.app.lists.setMember(listId, listMembership.accountId, checked)
                }
            }
        }
    }

    // G02 — every shortcut, from the same table the menus are built from.
    Dialog {
        id: shortcutsSheet
        anchors.centerIn: parent
        width: Math.min(window.width - 60, 520)
        height: Math.min(window.height - 60, 560)
        modal: true
        title: qsTr("Keyboard shortcuts")
        standardButtons: Dialog.Close
        readonly property var listKeys: [
            { title: qsTr("Next post"), keys: "J  ↓" }, { title: qsTr("Previous post"), keys: "K  ↑" },
            { title: qsTr("Open the post"), keys: "O  ↵" }, { title: qsTr("Favorite"), keys: "L" },
            { title: qsTr("Boost"), keys: "B" }, { title: qsTr("Reply"), keys: "R" },
            { title: qsTr("Bookmark"), keys: "D" },
            { title: qsTr("Show or hide what a warning covers"), keys: "X" },
            { title: qsTr("Quick Look"), keys: qsTr("Space") }]
        contentItem: ListView {
            clip: true
            model: shortcutsSheet.listKeys.concat(chrome.shortcuts())
            section.property: "menu"
            section.delegate: Text {
                required property string section
                textFormat: Text.PlainText
                text: section.length > 0 ? section : qsTr("In a list of posts")
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                font.bold: true
                topPadding: Theme.s2
            }
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width
                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.title; color: Theme.label
                       font.pointSize: Theme.footnote }
                Text { textFormat: Text.PlainText; text: modelData.keys; color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
            }
        }
    }

    // G03 — Go to…: every destination, action and account, by typing.
    Popup {
        id: palette
        anchors.centerIn: parent
        width: Math.min(window.width - 80, 560)
        height: Math.min(window.height - 120, 420)
        modal: true
        padding: Theme.s2
        property var entries: []
        function openPalette() {
            const list = []
            for (const index of sidebar.order) {
                const mode = sidebar.modes[index]
                if (sidebar.shows(index) && (!mode.signedIn || window.app.signedIn)) {
                    list.push({ title: mode.name, detail: qsTr("Go to"), run: () => window.showMode(index) })
                }
            }
            for (const name of window.actions.menus) {
                for (const entry of window.actions.entries(name)) {
                    if (window.actions.isEnabled(entry.id)) {
                        list.push({ title: entry.title.replace("…", ""), detail: window.actions.menuTitle(name) + (entry.shortcut ? "  ·  " + entry.shortcut : ""),
                                    run: () => window.actions.trigger(entry.id) })
                    }
                }
            }
            for (const entry of serverPages.entries) {
                list.push({ title: entry.title, detail: qsTr("Go to"), run: () => window.app.pages.open(entry.page) })
            }
            for (let row = 0; row < window.app.accounts.count; ++row) {
                const account = window.app.accounts.get(row)
                if (!account.active) {
                    list.push({ title: qsTr("Switch to %1").arg(account.displayName || account.handle),
                                detail: account.handle, run: () => window.app.switchToAccountAt(row) })
                }
            }
            palette.entries = list
            paletteField.text = ""
            paletteList.currentIndex = 0
            palette.open()
            paletteField.forceActiveFocus()
        }
        function run(index) {
            const shown = paletteList.model
            if (index >= 0 && index < shown.length) {
                palette.close()
                shown[index].run()
            }
        }
        contentItem: ColumnLayout {
            spacing: Theme.s2
            TextField {
                id: paletteField
                Layout.fillWidth: true
                placeholderText: qsTr("Go to or do…")
                Keys.onDownPressed: paletteList.incrementCurrentIndex()
                Keys.onUpPressed: paletteList.decrementCurrentIndex()
                Keys.onReturnPressed: palette.run(paletteList.currentIndex)
                Keys.onEnterPressed: palette.run(paletteList.currentIndex)
                onTextChanged: paletteList.currentIndex = 0
                Accessible.name: qsTr("Go to or do")
            }
            ListView {
                id: paletteList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: palette.entries.filter((e) => paletteField.text.length === 0
                    || e.title.toLowerCase().indexOf(paletteField.text.toLowerCase()) >= 0
                    || e.detail.toLowerCase().indexOf(paletteField.text.toLowerCase()) >= 0)
                highlightMoveDuration: 0
                delegate: ItemDelegate {
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    highlighted: ListView.isCurrentItem
                    onClicked: palette.run(index)
                    contentItem: RowLayout {
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.title; color: Theme.label
                               font.pointSize: Theme.footnote; elide: Text.ElideRight }
                        Text { textFormat: Text.PlainText; text: modelData.detail; color: Theme.tertiaryLabel; font.pointSize: Theme.caption }
                    }
                }
            }
        }
    }

    // G22 — the window's one audio player: sound keeps playing whatever
    // mode is on screen. The queue is the list the track was started from.
    /// G20 — the video open on the watch page, or null.
    property var watching: null
    PopOutPlayer { id: popOut }
    property var audioTrack: null
    property var audioQueue: []
    property int audioIndex: -1
    /// As the person set it; the sleep timer fades from there.
    property int audioVolume: 100
    Connections {
        target: window.app.media.sleepTimer
        function onExpired() { audioPlayer.pause() }
    }
    function playAudio(queue, index) {
        window.audioQueue = queue
        window.audioIndex = index
        window.audioTrack = queue[index]
        audioPlayer.muted = false
        audioPlayer.source = window.audioTrack.url
        audioPlayer.play()
    }
    function stepAudio(delta) {
        const next = window.audioIndex + delta
        if (next >= 0 && next < window.audioQueue.length) {
            window.playAudio(window.audioQueue, next)
        }
    }
    function stopAudio() {
        audioPlayer.stop()
        window.app.media.sleepTimer.cancel()
        window.audioTrack = null
        window.app.media.clear()
    }
    MpvPlayer {
        id: audioPlayer
        audioOnly: true
        visible: false
        width: 0
        height: 0
        onErrorOccurred: message => toast.show(message)
        volume: Math.round(window.audioVolume * window.app.media.sleepTimer.fade)
        speed: window.app.media.speed
        onFinished: if (window.app.media.sleepTimer.carriesOn()) window.stepAudio(1)
        onSpeedChanged: window.reportNowPlaying()
        onPlayingChanged: window.reportNowPlaying()
        onDurationChanged: window.reportNowPlaying()
    }
    function reportNowPlaying() {
        if (window.audioTrack !== null) {
            window.app.media.update(window.audioTrack.title, window.audioTrack.artist,
                                    window.audioTrack.artwork || "", audioPlayer.duration,
                                    audioPlayer.position, audioPlayer.playing)
        }
    }
    // G112 — the system's media keys and Now Playing.
    Connections {
        target: window.app.media
        function onPlayRequested() { audioPlayer.play() }
        function onPauseRequested() { audioPlayer.pause() }
        function onToggleRequested() { audioPlayer.togglePlay() }
        function onNextRequested() { window.stepAudio(1) }
        function onPreviousRequested() { window.stepAudio(-1) }
        function onStopRequested() { window.stopAudio() }
    }

    // G47, G48 — File → Drafts… and Scheduled Posts….
    Dialog {
        id: draftsWindow
        anchors.centerIn: parent
        width: Math.min(window.width - 60, 560)
        height: Math.min(window.height - 60, 480)
        modal: true
        title: qsTr("Posts not yet out")
        standardButtons: Dialog.Close
        property string section: "drafts"
        // Set on opening rather than bound: the tabs change it from inside.
        onAboutToShow: draftsList.section = draftsWindow.section
        contentItem: DraftsList {
            id: draftsList
            onOpened: draftsWindow.close()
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
        title: moderationConfirm.blocking ? qsTr("Block %1?").arg(Theme.plain(moderationConfirm.name))
                                          : qsTr("Mute %1?").arg(Theme.plain(moderationConfirm.name))
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAboutToShow: {
            standardButton(Dialog.Ok).text = moderationConfirm.blocking ? qsTr("Block")
                                                                        : qsTr("Mute")
            muteDuration.currentIndex = 0
            muteActivities.checked = true
        }
        onAccepted: moderationConfirm.blocking
                    ? window.app.blockAccount(moderationConfirm.accountId)
                    : window.app.muteAccountFor(moderationConfirm.accountId,
                                                muteDuration.seconds[muteDuration.currentIndex],
                                                muteActivities.checked)
        ColumnLayout {
            width: moderationConfirm.availableWidth
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: moderationConfirm.blocking
                      ? qsTr("They won't be able to follow you or see your posts, and you "
                             + "won't see theirs.")
                      : qsTr("You won't see their posts. They won't be told.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            // G60 — for how long, and whether Activities hears from them.
            ComboBox {
                id: muteDuration
                Layout.fillWidth: true
                visible: !moderationConfirm.blocking
                readonly property var seconds: [0, 3600, 86400, 604800]
                model: [qsTr("Until I unmute"), qsTr("For an hour"), qsTr("For a day"),
                        qsTr("For a week")]
                Accessible.name: qsTr("How long")
            }
            CheckBox {
                id: muteActivities
                visible: !moderationConfirm.blocking
                text: qsTr("Hide them from Activities too")
                checked: true
            }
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
                text: qsTr("Paste a Fediverse post or profile address, or a handle such as @name@server. "
                           + "Your server needs to be able to resolve it.")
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
                textFormat: Text.PlainText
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
        title: qsTr("Sign out of %1?").arg(Theme.plain(window.app.handle))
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
            textFormat: Text.PlainText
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
        // A screen reader says it, wherever its cursor is.
        Accessible.role: Accessible.AlertMessage
        Accessible.name: toastText.text

        function show(message) {
            toastText.text = message
            toast.opacity = 1
            hideTimer.restart()
            toast.Accessible.announce(message, Accessible.Assertive)
        }

        Text {
            id: toastText
            textFormat: Text.PlainText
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
        target: window.posts
        enabled: typeof startupOpenMedia !== "undefined" && startupOpenMedia
        property bool done: false
        function onCountChanged() {
            if (done || window.posts.count === 0) {
                return
            }
            // Find the first row that actually has media to show.
            for (let i = 0; i < Math.min(20, window.posts.count); ++i) {
                const a = window.posts.attachmentsAt(i)
                if (a.length > 0) {
                    done = true
                    mediaViewer.show(a, 0, window.posts.authorNameAt(i))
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
        onActivated: window.closeTopLayer()
    }
    Shortcut {
        // Back, as every browser and file manager has it; ⌘[ or Ctrl+[ is
        // the menu's.
        sequence: "Alt+Left"
        enabled: window.detailTop !== "" && !mediaViewer.open
        onActivated: window.goBack()
    }
    function closeTopLayer() {
        if (mediaViewer.open) mediaViewer.close()
        else if (peek.opened) peek.close()
        else window.goBack()
    }

    // The sidebar where there is no room for its column.
    Popup {
        id: sidebarSheet
        parent: Overlay.overlay
        x: window.LayoutMirroring.enabled ? window.width - width : 0
        width: 260
        height: window.height
        padding: 0
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        contentItem: Item {
            LayoutMirroring.enabled: window.LayoutMirroring.enabled
            LayoutMirroring.childrenInherit: true
        }
        background: Rectangle {
            color: Theme.background
            topRightRadius: Theme.radius
            bottomRightRadius: Theme.radius
        }
        onOpened: sidebar.focusCurrent()
    }
    onMediumChanged: if (window.medium) sidebarSheet.close()

    // 05 §2 — GNOME: the window draws its own frame. Rounded corners clip
    // the whole content while the window is neither maximised nor full
    // screen; the frame adds the outline and the resize edges.
    // Qt's software renderer (a broken GPU driver, some VMs) cannot run the
    // corner shader and would draw nothing at all; square corners there.
    readonly property bool roundedCorners: window.look.headerBar && window.visibility === Window.Windowed
                                           && columns.GraphicsInfo.api !== GraphicsInfo.Software
    Component {
        id: cornerMask
        ShaderEffect {
            readonly property real radius: windowFrame.radius
            readonly property size size: Qt.size(width, height)
            fragmentShader: "shaders/roundedcorners.frag.qsb"
        }
    }
    WindowFrame {
        id: windowFrame
        hostWindow: window
    }
    // Windows' title bar follows the app's scheme, not just the system's.
    Connections {
        target: Theme
        function onDarkChanged() { window.look.setDark(window, Theme.dark) }
    }
    /// The window buttons, on the side the person's button layout puts
    /// them (GNOME). The header nearest each side carries them.
    readonly property var leadingButtons: window.look.headerBar && window.look.system
                                          ? window.look.system.windowButtonsLeft : []
    readonly property var trailingButtons: window.look.headerBar && window.look.system
                                           ? window.look.system.windowButtonsRight : []
    readonly property bool detailShown: detailColumn.visible

    RowLayout {
        id: columns
        anchors.fill: parent
        // Behind the media viewer nothing is reached with Tab.
        enabled: !mediaViewer.open
        spacing: 0
        layer.enabled: window.roundedCorners
        layer.effect: cornerMask

        Item {
            id: sidebarColumn
            Layout.preferredWidth: 216
            Layout.fillHeight: true
            visible: window.sidebarDocked
            // One sidebar, in its column or in the sheet over the window.
            Sidebar {
                id: sidebar
                parent: window.sidebarDocked ? sidebarColumn : sidebarSheet.contentItem
                anchors.fill: parent
                leadingButtons: window.sidebarDocked ? window.leadingButtons : []
                raised: !window.sidebarDocked
                onModeChosen: { window.cancelPendingPlaceRestore(); window.revealContent() }
                onSettingsRequested: { sidebarSheet.close(); settingsWindow.open() }
                onStatisticsRequested: { sidebarSheet.close(); window.app.pages.open("statistics") }
                onYearRequested: { sidebarSheet.close(); window.app.pages.open("year") }
                onFollowRequestsRequested: window.showActivities()
                onSignOutRequested: { sidebarSheet.close(); signOutConfirm.open() }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !window.detailPushed
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 1
                color: Theme.separator
            }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Toolbar. On macOS this merges into the unified title bar; on
            // GNOME it is a header bar, the title bar itself; the three
            // chromes differ here and nowhere below — 05 §2.
            // Before anything is signed in it carries only the window's own
            // buttons and menu, and only where nothing else does (GNOME).
            Rectangle {
                id: toolbar
                Layout.fillWidth: true
                implicitHeight: Theme.headerHeight
                visible: !window.showSignIn || Theme.headerBar
                /// Room for words, or only for signs.
                readonly property bool roomy: toolbar.width - window.startInset >= 560
                color: Theme.background
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
                HeaderBarArea { anchors.fill: parent }
                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: window.startInset + Theme.s4
                        rightMargin: Theme.s4
                        topMargin: window.look.contentUnderTitleBar && !Theme.headerBar ? Theme.s2 : 0
                    }
                    spacing: Theme.s3
                    WindowControls {
                        buttons: window.sidebarDocked ? [] : window.leadingButtons
                    }
                    SidebarButton {
                        visible: !window.medium && !window.showSignIn
                        onClicked: sidebarSheet.open()
                    }
                    Text {
                        // The switcher names the source itself.
                        visible: !sourceSwitcher.visible && !window.showSignIn
                        Layout.maximumWidth: toolbar.width / 2
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: window.app.connected && sidebar.currentMode === 0
                              ? window.app.timelineName
                              : sidebar.modes[sidebar.currentMode].name
                        color: Theme.label
                        font.pointSize: Theme.title3
                        font.weight: Font.Bold
                    }
                    // G12 — My Feed, Local, Global: whose posts the list
                    // shows. Hidden when there is nothing to choose.
                    SourceSwitcher {
                        id: sourceSwitcher
                        Layout.fillWidth: true
                        Layout.maximumWidth: implicitWidth
                        visible: window.app.connected && sidebar.currentMode === 0
                                 && (window.app.sourceChoices.length > 1 || window.pinnedChoices.length > 0)
                        // G26 — the pinned feeds follow My Feed, Local, Global.
                        choices: window.app.sourceChoices.concat(window.pinnedChoices)
                        current: window.pinnedKey.length > 0 ? window.pinnedKey : window.app.source
                        onChosen: (key) => {
                            window.cancelPendingPlaceRestore()
                            if (key.startsWith("pinned:")) {
                                window.pinnedKey = key
                                window.app.showPinned(settings.pinnedFeeds[Number(key.substring(7))])
                            } else {
                                window.pinnedKey = ""
                                window.app.setSource(key)
                            }
                        }
                    }
                    ToolButton {
                        visible: window.app.signedIn && sidebar.currentMode === 0 && !window.showSignIn
                        contentItem: Icon { name: "add"; fallback: "+"; size: 14; color: Theme.secondaryLabel }
                        Accessible.name: qsTr("Pin a feed")
                        ToolTip.text: qsTr("Pin a list, a hashtag or your bookmarks beside My Feed")
                        ToolTip.visible: hovered
                        onClicked: pinnedEditor.open()
                    }
                    Item { Layout.fillWidth: true }

                    ToolButton {
                        visible: !toolbar.roomy && !window.showSignIn
                        enabled: window.app.signedIn
                        contentItem: Icon { name: "edit"; fallback: "✎"; size: 16; color: Theme.accent }
                        Accessible.name: qsTr("New post")
                        ToolTip.text: window.app.signedIn ? qsTr("New post") : qsTr("Sign in to post")
                        ToolTip.visible: hovered
                        onClicked: composerWindow.open()
                    }
                    Button {
                        visible: toolbar.roomy && !window.showSignIn
                        text: qsTr("New post")
                        // The window's one primary action, drawn as each
                        // platform draws one (WinUI's accent button,
                        // libadwaita's suggested-action).
                        highlighted: Theme.look !== "mac"
                        enabled: window.app.signedIn
                        onClicked: composerWindow.open()
                        ToolTip.text: qsTr("Sign in to post")
                        ToolTip.visible: hovered && !window.app.signedIn
                    }

                    Text {
                        // 05 §11 — disconnected is distinct from offline, and
                        // a person who can see the difference will not report
                        // the second as the first.
                        visible: toolbar.roomy && !window.showSignIn
                        Layout.maximumWidth: 200
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: window.app.connected ? window.app.serverName
                                                : qsTr("Not connected")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    PrimaryMenuButton {
                        actions: window.actions
                    }
                    WindowControls {
                        buttons: window.detailShown ? [] : window.trailingButtons
                    }
                }
            }

            // 04 §5 — the posts kept on this computer were damaged, can't be
            // kept, or belong to a newer version.
            Rectangle {
                id: storeBanner
                Layout.fillWidth: true
                visible: window.app.storeNotice.length > 0
                implicitHeight: storeRow.implicitHeight + Theme.s1 * 2
                color: Theme.surface
                Accessible.role: Accessible.AlertMessage
                Accessible.name: window.app.storeNotice
                RowLayout {
                    id: storeRow
                    anchors { fill: parent; margins: Theme.s1
                              leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    spacing: Theme.s2
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: window.app.storeNotice
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                    Button {
                        flat: true
                        text: qsTr("OK")
                        font.pointSize: Theme.caption
                        onClicked: window.app.dismissStoreNotice()
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }

            // G06 — nothing signed in: the sign-in screen, in place of the
            // content, until an account or a server is there.
            SignInView {
                id: inlineSignIn
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: window.showSignIn
                flow: window.app.signInFlow
                pledge: window.app.pledge
                finder: window.app.serverFinder
                standalone: true
            }

        // Everything a server or an account shows.
        ColumnLayout {
            id: modePanes
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !window.showSignIn
            spacing: 0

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
                onVisibleChanged: if (visible) Accessible.announce(Accessible.name, Accessible.Assertive)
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

            // G14 — no reply from the server: what shows is the cache, and
            // the list says so rather than looking merely quiet.
            Rectangle {
                Layout.fillWidth: true
                readonly property var feed: window.feedForMode(sidebar.currentMode)
                visible: !window.app.sessionExpired
                         && (feed ? feed.offline && feed.model.count > 0
                                  : window.app.offline && sidebar.currentMode === 0)
                implicitHeight: offlineText.implicitHeight + Theme.s2 * 2
                color: Theme.surface
                Accessible.role: Accessible.AlertMessage
                Accessible.name: offlineText.text
                onVisibleChanged: if (visible) Accessible.announce(offlineText.text, Accessible.Polite)
                Text {
                    id: offlineText
                    anchors { fill: parent; margins: Theme.s2
                              leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    text: qsTr("Offline — showing what's cached")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }

            // G06 — reading a server without an account says so, with the
            // way in and the way out.
            Rectangle {
                Layout.fillWidth: true
                visible: window.app.connected && !window.app.hasAccount
                         && sidebar.currentMode === 0
                implicitHeight: guestRow.implicitHeight + Theme.s2 * 2
                color: Theme.surface
                RowLayout {
                    id: guestRow
                    anchors { fill: parent; margins: Theme.s2
                              leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    spacing: Theme.s2
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("You're reading %1 without signing in.")
                                  .arg(window.app.serverName)
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                    Button {
                        flat: true
                        text: window.app.signingIn ? qsTr("Waiting…") : qsTr("Sign in…")
                        enabled: !window.app.signingIn
                        font.pointSize: Theme.caption
                        onClicked: window.app.signIn()
                    }
                    Button {
                        flat: true
                        text: qsTr("Use another server")
                        font.pointSize: Theme.caption
                        onClicked: window.app.disconnectFromServer()
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }

            // A refresh the server refused (not offline): said once, over
            // what is cached.
            Rectangle {
                Layout.fillWidth: true
                visible: window.app.timelineError.length > 0 && !window.app.offline
                         && sidebar.currentMode === 0
                implicitHeight: errorText.implicitHeight + Theme.s2 * 2
                color: Theme.surface
                Accessible.role: Accessible.AlertMessage
                Accessible.name: errorText.text
                onVisibleChanged: if (visible) Accessible.announce(errorText.text, Accessible.Polite)
                Text {
                    id: errorText
                    anchors { fill: parent; margins: Theme.s2
                              leftMargin: Theme.s4; rightMargin: Theme.s4 }
                    textFormat: Text.PlainText
                    text: window.app.timelineError
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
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
                    onOpenEvent: (kind, event) => window.openNotificationEvent(kind, event)
                }
            }
            // G15 — opening Activities reads them. In the focused window only
            // (08 §5): a window behind others has not been read, and its
            // activities still raise desktop notifications and the badge.
            Binding {
                target: window.app
                property: "notificationsVisible"
                value: sidebar.currentMode === sidebar.notificationsMode && window.active
            }

            // G23 — News, where the server can pick it out and the reader
            // switched it on.
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.newsMode
                visible: active
                sourceComponent: NewsMode {
                    feed: window.app.news
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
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
                active: sidebar.currentMode === 3 && window.watching === null
                visible: active
                sourceComponent: VideoMode {
                    feed: window.app.video
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenVideo: (video) => window.watching = video
                }
            }
            // G20 — a video's own page, in place of the grid.
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === 3 && window.watching !== null
                visible: active
                sourceComponent: WatchPane {
                    video: window.watching
                    onCloseRequested: window.watching = null
                    onPopOutRequested: (url, position, title, muted) => popOut.play(url, position, title, muted)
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
                    playingId: window.audioTrack ? window.audioTrack.statusId : ""
                    onOpenStatus: (id) => window.app.openThread(id)
                    onPlayRequested: (queue, index) => window.playAudio(queue, index)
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
            // G74 — people, hashtags, posts and links worth a look.
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: sidebar.currentMode === sidebar.discoverMode
                visible: active
                sourceComponent: DiscoverPane {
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
                    onReplyTo: (handles) => window.draft.compose(handles + " ", "direct")
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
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

            // G18 — what you posted on this day, and the week in review.

            LookingBack {
                id: lookingBack
                Layout.fillWidth: true
                visible: sidebar.currentMode === 0 && window.pinnedKey.length === 0
                         && window.app.source === "home" && wanted
            }

            ForYouBanner {
                Layout.fillWidth: true
                visible: sidebar.currentMode === 0 && window.pinnedKey.length === 0
                         && window.app.source === "interests" && wanted
            }

            // G26 — a pinned feed, in place of My Feed while it is chosen.
            SavedFeedPane {
                id: pinnedPane
                Layout.fillWidth: true
                Layout.fillHeight: visible
                Layout.preferredHeight: visible ? -1 : 0
                visible: sidebar.currentMode === 0 && window.pinnedKey.length > 0
                saved: window.app.pinnedFeed
                pinned: true
                onOpenStatus: (id) => window.app.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }

            ListView {
                id: timeline

                // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.

                activeFocusOnTab: true

                currentIndex: -1

                Keys.onPressed: (event) => { if (ListKeys.handle(timeline, event, window.app)) event.accepted = true }
                visible: sidebar.currentMode === 0 && window.pinnedKey.length === 0
                Layout.fillWidth: true
                Layout.fillHeight: visible
                Layout.preferredHeight: visible ? -1 : 0
                clip: true
                model: window.posts
                // 05 §4 — reuseItems, and a cacheBuffer of roughly two screens.
                reuseItems: true
                cacheBuffer: height * 2
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                /// The top row is in view: new posts join at once.
                readonly property bool atTop: timeline.contentY <= timeline.originY + 4

                onContentYChanged: {
                    // Read before rows arrive: an insertion above keeps the
                    // rows in view where they are and leaves contentY alone.
                    timeline.wasAtTop = timeline.atTop
                    markerTimer.restart()
                    // What For you learns from: posts scrolled straight past.
                    window.app.pages.forYou.onScreen(indexAt(contentX, contentY + 1),
                                                     indexAt(contentX, contentY + height - 1),
                                                     window.app.source)
                    if (!window.app.connected || count === 0) {
                        return
                    }
                    // Triggered ten rows from the end, one request in flight
                    // at a time (the controller drops re-entrant calls).
                    const last = indexAt(contentX, contentY + height)
                    if (last < 0 || last >= count - 10) {
                        window.app.loadOlder()
                    }
                }
                // Rows arriving at the top while the reader is there are
                // shown, not slid in above the view.
                property bool wasAtTop: true
                onCountChanged: if (timeline.wasAtTop) timeline.positionViewAtBeginning()

                // G15 — the home read marker follows the top of the view,
                // once scrolling has settled for a moment.
                Timer {
                    id: markerTimer
                    interval: 1000
                    onTriggered: {
                        if (!timeline.visible || timeline.count === 0) return
                        const row = Math.max(0, timeline.indexAt(timeline.contentX,
                                                                 timeline.contentY + 1))
                        window.app.markReadUpTo(timeline.model.entryIdFrom(row))
                        if (window.placeRestored) settings.setPlace("anchor", timeline.model.statusIdAt(row))
                    }
                }

                // G17 — above My Feed only, as the web app and Apple place it.
                header: Item {
                    width: timeline.width
                    readonly property bool shown: window.app.signedIn
                                                  && window.app.source === "home"
                                                  && window.app.announcements.count > 0
                    height: shown ? card.implicitHeight + Theme.s3 * 2 : 0
                    visible: shown
                    // Arriving while the reader is at the top, it is shown
                    // rather than slid in above the view.
                    onHeightChanged: if (timeline.wasAtTop) timeline.positionViewAtBeginning()
                    AnnouncementsCard {
                        id: card
                        anchors { left: parent.left; right: parent.right; top: parent.top
                                  margins: Theme.s3 }
                        announcements: window.app.announcements
                        onLinkActivated: (link) => window.app.openUrl(link)
                    }
                }

                // The row wires its own post actions; see StatusRow. A gap
                // in the cache draws as a row that loads it (G14).
                delegate: DelegateChooser {
                    role: "isGapMarker"
                    DelegateChoice {
                        roleValue: true
                        delegate: Item {
                            id: gapRow
                            required property string statusId
                            readonly property bool loading: window.app.fillingGap === gapRow.statusId
                            width: ListView.view ? ListView.view.width : 600
                            implicitHeight: 44
                            Rectangle {
                                anchors { left: parent.left; right: parent.right
                                          bottom: parent.bottom }
                                height: 1
                                color: Theme.separator
                            }
                            Button {
                                anchors.centerIn: parent
                                flat: true
                                enabled: !gapRow.loading && window.app.connected
                                text: gapRow.loading ? qsTr("Loading…")
                                                     : qsTr("Load the posts in between")
                                font.pointSize: Theme.footnote
                                onClicked: window.app.loadGap(gapRow.statusId)
                            }
                        }
                    }
                    DelegateChoice {
                        delegate: StatusRow {
                            onOpenRequested:  (id) => window.app.openThread(id)
                            onMediaRequested: (a, i, who) => mediaViewer.show(a, i, who)
                        }
                    }
                }

                // G14 — new posts wait here while the reader is further down.
                Button {
                    id: newPostsPill
                    z: 10
                    anchors { top: parent.top; horizontalCenter: parent.horizontalCenter
                              topMargin: Theme.s3 }
                    visible: window.app.newPostsCount > 0
                    text: qsTr("%n new post(s)", "", window.app.newPostsCount)
                    font.pointSize: Theme.footnote
                    onClicked: window.app.showNewPosts()
                    background: Rectangle {
                        radius: height / 2
                        color: Theme.accent
                    }
                    contentItem: Text {
                        textFormat: Text.PlainText
                        text: newPostsPill.text
                        font: newPostsPill.font
                        color: Theme.accentText
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    leftPadding: Theme.s4
                    rightPadding: Theme.s4
                    Accessible.name: newPostsPill.text
                }
                ForYouUndo {
                    anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter
                              bottomMargin: Theme.s4 }
                }
                Connections {
                    target: window.app
                    function onNewPostsShown() {
                        timeline.wasAtTop = true
                        timeline.positionViewAtBeginning()
                    }
                    function onSourceChanged() {
                        timeline.wasAtTop = true
                        timeline.positionViewAtBeginning()
                    }
                }
                Binding {
                    target: window.app
                    property: "readingAtTop"
                    value: timeline.atTop
                    when: timeline.visible
                }

                // 05 §11 — every list has three non-default states and each
                // is designed, not a spinner.
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(360, parent.width - Theme.s6)
                    visible: timeline.count === 0
                    spacing: Theme.s2
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        text: window.app.timelineLoading ? qsTr("Looking…")
                              : window.app.offline ? qsTr("You're offline")
                                                   : qsTr("Nothing here yet")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.body
                        wrapMode: Text.Wrap
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        visible: window.app.connected && !window.app.timelineLoading
                                 && !window.app.sessionExpired
                                 && window.app.timelineError.length === 0
                        text: window.app.offline
                              ? qsTr("Posts show up here as soon as the server answers again.")
                              : window.app.source === "home"
                              ? qsTr("Follow people and their posts show up here.")
                              : window.app.source === "interests"
                              ? qsTr("For you ranks posts from the people you follow, what you read and what is popular. Follow a few people, or read a little.")
                              : qsTr("No posts here yet.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                    }
                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: window.app.connected && !window.app.timelineLoading
                                 && (window.app.offline || window.app.timelineError.length > 0)
                        flat: true
                        text: qsTr("Try again")
                        onClicked: window.app.refresh()
                    }
                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: window.app.signedIn && !window.app.timelineLoading
                                 && !window.app.offline && window.app.timelineError.length === 0
                                 && window.app.source === "home"
                        flat: true
                        text: qsTr("Find people to follow")
                        onClicked: gettingStarted.start()
                    }
                    // Android's way out of an empty My Feed.
                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: window.app.connected && !window.app.timelineLoading
                                 && !window.app.offline && window.app.timelineError.length === 0
                                 && window.app.source === "home"
                                 && window.app.sourceChoices.some((c) => c.key === "local")
                        flat: true
                        text: qsTr("See what's happening on this server")
                        onClicked: window.app.setSource("local")
                    }
                }
            }
            // G22 — what is playing, under whatever is on screen.
            MiniPlayer {
                Layout.fillWidth: true
                player: audioPlayer
                track: window.audioTrack
                media: window.app.media
                volume: window.audioVolume
                onVolumeRequested: (value) => window.audioVolume = value
                onSeeked: window.reportNowPlaying()
                onPreviousRequested: window.stepAudio(-1)
                onNextRequested: window.stepAudio(1)
                onStopRequested: window.stopAudio()
                onOpenRequested: if (window.audioTrack) window.app.openThread(window.audioTrack.statusId)
            }
        }
        }
        }

        // G113 — Show Columns: Activities beside My Feed, on a wide window.
        Rectangle {
            Layout.preferredWidth: 380
            Layout.fillHeight: true
            visible: settings.showColumns && window.width >= 1280 && window.app.signedIn
                     && !window.showSignIn && sidebar.currentMode !== sidebar.notificationsMode
            color: Theme.background
            Rectangle { anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                        width: 1; color: Theme.separator }
            Loader {
                anchors { fill: parent; leftMargin: 1 }
                active: parent.visible
                // Shown is asked for, as opening Activities does.
                onLoaded: window.app.refreshNotifications()
                sourceComponent: NotificationPane {
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenEvent: (kind, event) => window.openNotificationEvent(kind, event)
                }
            }
        }

        // The detail column: the selected status's thread, a profile, or the
        // media viewer.
        Rectangle {
            id: detailColumn
            // A thread draws the same rows as a list now (G30), with a reply
            // field; it needs the room a profile has.
            // G113 — the reading column grows to the person's chosen width;
            // the room past it goes to the thread or profile beside it.
            Layout.preferredWidth: Math.max(380, columns.width - (window.sidebarDocked ? sidebarColumn.width : 0)
                                                 - window.readingMax - window.extraColumnsWidth)
            Layout.fillWidth: window.detailPushed
            Layout.fillHeight: true
            visible: !window.showSignIn && window.detailTop !== ""
            color: Theme.background
            readonly property int startInset: !window.detailPushed ? 0
                : window.startInset + (detailStartControls.visible ? detailStartControls.width + Theme.s2 : 0)
            function focusTop() {
                const pane = window.detailTop === "profile" ? profilePane
                           : window.detailTop === "saved" ? savedPane : threadPane
                pane.focusList()
            }
            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 1
                color: Theme.separator
            }
            // 05 §1 — the detail column holds one of three things, the
            // most recently opened on top, because a thread and a profile
            // side by side in 320 px is neither.
            // GNOME: the rightmost header bar carries the window buttons;
            // each pane leaves them room.
            WindowControls {
                id: detailControls
                z: 2
                anchors { right: parent.right; rightMargin: Theme.s3; top: parent.top
                          topMargin: (Theme.headerHeight - height) / 2 }
                buttons: window.trailingButtons
            }
            WindowControls {
                id: detailStartControls
                z: 2
                anchors { left: parent.left; leftMargin: Theme.s3; top: parent.top
                          topMargin: (Theme.headerHeight - height) / 2 }
                buttons: window.detailPushed && !window.sidebarDocked ? window.leadingButtons : []
            }
            ThreadPane {
                id: threadPane
                anchors.fill: parent
                showsBack: window.detailPushed
                onBackRequested: window.goBack()
                leadingInset: detailColumn.startInset
                trailingInset: detailControls.visible ? detailControls.width + Theme.s2 : 0
                visible: window.detailTop === "thread"
                onMediaRequested: (a, i, who) => mediaViewer.show(a, i, who)
            }
            ProfilePane {
                id: profilePane
                anchors.fill: parent
                leadingInset: detailColumn.startInset
                trailingInset: detailControls.visible ? detailControls.width + Theme.s2 : 0
                visible: window.detailTop === "profile"
                onOpenStatus: (id) => window.app.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                onEditProfileRequested: {
                    window.app.profileEditor.begin()
                    editProfileDialog.open()
                }
                // G60 — Message: a direct message to them, in the composer.
                onMessageRequested: (handle) => window.draft.compose(handle + " ", "direct")
            }
            SavedFeedPane {
                id: savedPane
                anchors.fill: parent
                leadingInset: detailColumn.startInset
                trailingInset: detailControls.visible ? detailControls.width + Theme.s2 : 0
                visible: window.detailTop === "saved"
                onOpenStatus: (id) => window.app.openThread(id)
                onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
            }
        }

        // G113 — Show Trends: what is moving on the server, at the side of a
        // very wide window.
        Rectangle {
            Layout.preferredWidth: 320
            Layout.fillHeight: true
            visible: settings.showTrends && !desktop.focusMode && window.width >= 1500 && !window.showSignIn
                     && sidebar.currentMode !== sidebar.searchMode
            color: Theme.sidebarFill
            Rectangle { anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                        width: 1; color: Theme.separator }
            Loader {
                anchors { fill: parent; leftMargin: 1 }
                active: parent.visible
                sourceComponent: DiscoverPane {
                    onOpenStatus: (id) => window.app.openThread(id)
                    onOpenProfile: (id) => window.app.openProfile(id)
                    onOpenMedia: (a, i, who) => mediaViewer.show(a, i, who)
                }
            }
        }
    }

    // G110 — drop text, a link or pictures anywhere on the window to start a
    // post with them. The composer window takes drops of its own.
    DropArea {
        id: dropToPost
        anchors.fill: parent
        enabled: window.app.signedIn
        keys: ["text/uri-list", "text/plain"]
        onEntered: (drag) => {
            drag.accepted = drag.hasUrls || drag.hasText
            if (drag.accepted) drag.acceptProposedAction()
        }
        onDropped: (drop) => {
            const files = []
            let text = ""
            for (const u of drop.urls) {
                const s = u.toString()
                if (s.startsWith("file:")) files.push(u)
                else text += (text ? " " : "") + s
            }
            if (!text && drop.hasText && files.length === 0) text = drop.text
            window.app.composeWith(text, files)
            drop.acceptProposedAction()
        }
        Rectangle {
            anchors.fill: parent
            visible: dropToPost.containsDrag
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.08)
            border.width: 2
            border.color: Theme.accent
            radius: Theme.radius
            Rectangle {
                anchors.centerIn: parent
                width: dropLabel.implicitWidth + Theme.s5 * 2
                height: dropLabel.implicitHeight + Theme.s3 * 2
                radius: height / 2
                color: Theme.surfaceRaised
                border.width: 1
                border.color: Theme.separator
                Text {
                    id: dropLabel
                    anchors.centerIn: parent
                    text: qsTr("Drop to start a post")
                    color: Theme.label
                    font.pointSize: Theme.body
                }
            }
        }
    }
}
