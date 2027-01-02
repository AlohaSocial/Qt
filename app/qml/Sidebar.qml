// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

// 05 §1 — the feeds; then Activities, Direct messages, Discover, Search and
// Lists, in the web app's order; the account menu, with Settings in it, at
// the bottom.
Rectangle {
    id: root
    /// GNOME: the window buttons on the left, if the person has any there.
    property var leadingButtons: []
    /// Over the window rather than in it: no material is behind it there.
    property bool raised: false
    // Transparent where the platform draws a material behind the window.
    color: root.raised ? tokens.sidebarFill : Theme.sidebarFill

    property int currentMode: 0
    readonly property var app: session
    readonly property bool hasAccount: root.app.signedIn || root.app.sessionExpired
    /// The person picked a mode here, maybe the one already showing.
    signal modeChosen(int mode)
    signal settingsRequested()
    signal statisticsRequested()
    signal yearRequested()
    /// G05 — the account menu's items the shell carries out.
    signal followRequestsRequested()
    signal signOutRequested()

    // 06 §9 rule 3 — a mode with no server support is hidden, not broken.
    // News is gated on the server's only_news filter, so it is absent until
    // capability detection finds it.
    //
    // 05 §1 — the content modes first, then the ones that are about you
    // rather than about a feed. `signedIn` marks the ones that cannot work
    // for a reader who has not signed in; they are dimmed rather than hidden,
    // because their absence would look like a missing feature.
    //
    // G83 — `feed` names a feed the reader can switch off in Settings →
    // Feeds; those show only while on. The indices are the modes' ids (the
    // shell, --mode and the kept place use them) and never change; `order` is
    // how they are listed.
    property var modes: [
        { name: qsTr("My Feed"),       icon: "home", glyph: "⌂", badge: false, signedIn: false, feed: "home" },
        { name: qsTr("Activities"),    icon: "activities", glyph: "⚑", badge: true,  signedIn: true,  feed: "" },
        { name: qsTr("Photos"),        icon: "photos", glyph: "▣", badge: false, signedIn: false, feed: "photos" },
        { name: qsTr("Videos"),        icon: "videos", glyph: "▶", badge: false, signedIn: false, feed: "video" },
        { name: qsTr("Shorts"),        icon: "shorts", glyph: "↓", badge: false, signedIn: false, feed: "shorts" },
        { name: qsTr("Audio"),         icon: "audio", glyph: "♪", badge: false, signedIn: false, feed: "audio" },
        { name: qsTr("Search"),        icon: "search", glyph: "⌕", badge: false, signedIn: false, feed: "" },
        { name: qsTr("Direct messages"), icon: "messages", glyph: "✉", badge: true, signedIn: true, feed: "" },
        { name: qsTr("Lists"),         icon: "lists", glyph: "☰", badge: false, signedIn: true,  feed: "" },
        { name: qsTr("News"),          icon: "news", glyph: "▤", badge: false, signedIn: false, feed: "news" },
        { name: qsTr("Discover"),      icon: "globe", glyph: "◍", badge: false, signedIn: false, feed: "" }
    ]
    readonly property var order: [0, 2, 3, 4, 5, 9, 1, 7, 10, 6, 8]
    // Indices into `modes`, named so the shell does not carry magic numbers.
    readonly property int homeMode: 0
    readonly property int notificationsMode: 1
    readonly property int searchMode: 6
    readonly property int messagesMode: 7
    readonly property int listsMode: 8
    readonly property int newsMode: 9
    readonly property int discoverMode: 10

    function choose(mode) {
        if (root.modes[mode].signedIn && !root.app.signedIn) return
        root.currentMode = mode
        root.modeChosen(mode)
    }
    /// Puts the keyboard on the mode showing (the sidebar just opened).
    function focusCurrent() {
        const row = modeRows.itemAt(root.order.indexOf(root.currentMode))
        if (row) row.forceActiveFocus(Qt.TabFocusReason)
    }

    /// Up and Down between the rows that are listed.
    function moveFocus(from, by) {
        for (let i = from + by; i >= 0 && i < modeRows.count; i += by) {
            const row = modeRows.itemAt(i)
            if (row && row.visible) { row.forceActiveFocus(Qt.TabFocusReason); return }
        }
    }

    readonly property var enabledFeeds: root.app.settings.enabledFeeds
    /// Whether a mode is listed: not a feed, or a feed switched on.
    function shows(mode) {
        const feed = root.modes[mode].feed
        return feed.length === 0 || root.enabledFeeds.indexOf(feed) >= 0
    }
    /// The first feed still listed, for when the one on screen is switched
    /// off.
    function firstFeed() {
        for (const m of root.order) {
            if (root.modes[m].feed.length > 0 && root.shows(m)) return m
        }
        return root.searchMode
    }
    /// G05 — opens the account menu above its button.
    function openAccountMenu() {
        accountMenu.popup(accountButton, 0, -accountMenu.implicitHeight)
    }
    onEnabledFeedsChanged: if (!root.shows(root.currentMode)) root.currentMode = root.firstFeed()

    // The scrim sits between the material and the sidebar's contents.
    Rectangle {
        anchors.fill: parent
        color: Theme.sidebarScrim
        visible: chrome.vibrantSidebar && !root.raised
    }

    Rectangle {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 1
        color: Theme.separator
        // A vibrant sidebar needs no hairline: the material already reads as
        // a separate plane.
        visible: !chrome.vibrantSidebar
    }

    // 05 §2 — GNOME: the sidebar's own header bar, part of the title bar:
    // the app's name, and the window buttons when the person keeps them on
    // the left.
    Item {
        id: sidebarHeader
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: chrome.headerBar ? Theme.headerHeight : 0
        visible: chrome.headerBar
        HeaderBarArea { anchors.fill: parent }
        WindowControls {
            anchors { left: parent.left; leftMargin: Theme.s3; verticalCenter: parent.verticalCenter }
            buttons: root.leadingButtons
        }
        Text {
            anchors.centerIn: parent
            text: qsTr("Aloha Social")
            color: Theme.label
            font.pointSize: Theme.body
            font.bold: true
        }
    }

    ColumnLayout {
        anchors {
            fill: parent
            margins: Theme.s2
            // 05 §2 — clear the window's own close/minimise/zoom controls,
            // which float over the content once it runs under the title bar,
            // or the sidebar's header bar where there is one.
            topMargin: chrome.titleBarInset + sidebarHeader.height + Theme.s2
        }
        spacing: Theme.s3

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                id: modeRows
                model: root.order
                delegate: Rectangle {
                    id: modeRow
                    required property int modelData
                    required property int index
                    readonly property int modeIndex: modeRow.modelData
                    readonly property var mode: root.modes[modeRow.modelData]
                    visible: root.shows(modeRow.modeIndex)
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s1
                    Layout.rightMargin: Theme.s1
                    implicitHeight: Theme.sidebarRowHeight
                    // 05 §2 — the selection as the platform draws it: a
                    // rounded translucent fill (AppKit, GTK), WinUI's fill
                    // with an accent pill, Breeze's highlight-framed fill.
                    radius: Theme.sidebarRowRadius
                    readonly property bool selected: modeRow.modeIndex === root.currentMode
                    // G70 — Direct messages counts its unread conversations.
                    readonly property int unread: !modeRow.mode.badge ? 0
                                                : modeRow.modeIndex === root.messagesMode
                                                  ? session.conversations.unreadCount
                                                  : notificationModel.unread
                    color: modeRow.selected ? Theme.sidebarSelected
                         : itemHover.hovered ? Theme.sidebarHover : "transparent"
                    border.width: Theme.breeze && (modeRow.selected || itemHover.hovered) ? 1 : 0
                    border.color: modeRow.selected ? Theme.sidebarSelectionBorder
                                                   : Theme.sidebarHoverBorder
                    Rectangle {
                        visible: Theme.sidebarAccentBar && modeRow.selected
                        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                        width: 3
                        height: 16
                        radius: 1.5
                        color: Theme.accent
                    }
                    opacity: modeRow.mode.signedIn && !session.signedIn ? 0.45 : 1.0
                    HoverHandler { id: itemHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: root.choose(modeRow.modeIndex)
                    }
                    KeyboardPress {
                        arrows: true
                        onPressed: root.choose(modeRow.modeIndex)
                        onMoved: (by) => root.moveFocus(modeRow.index, by)
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: modeRow.unread > 0 ? qsTr("%1, %n unread", "", modeRow.unread).arg(modeRow.mode.name) : modeRow.mode.name
                    Accessible.checked: modeRow.selected
                    Accessible.description: modeRow.mode.signedIn && !session.signedIn
                                            ? qsTr("Sign in to use this") : ""

                    RowLayout {
                        anchors { fill: parent; leftMargin: Theme.s2
                                  rightMargin: Theme.s2 }
                        spacing: Theme.s2
                        Icon {
                            name: modeRow.mode.icon
                            fallback: modeRow.mode.glyph
                            size: 16
                            color: modeRow.selected && Theme.sidebarAccentIcon ? Theme.accent
                                 : Theme.adwaita || Theme.fluent ? Theme.label
                                 : Theme.secondaryLabel
                        }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: modeRow.mode.name
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            // AppKit marks a source-list selection with the
                            // fill, not with weight.
                            font.weight: modeRow.selected && Theme.sidebarSelectionBold
                                         ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                        // 05 §7 — the unread count, capped at 99 by the
                        // server, sits on the row it belongs to.
                        Rectangle {
                            visible: modeRow.unread > 0
                            implicitWidth: Math.max(16, badgeText.implicitWidth + 8)
                            implicitHeight: 16
                            radius: 8
                            color: Theme.accent
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: modeRow.unread
                                color: Theme.accentText
                                font.pointSize: Theme.caption
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }

        // G05 — the account menu: the reader's own profile, the places that
        // are about them, Settings, the accounts to switch to (G04), and
        // signing out. Saved, Drafts and Statistics are tabs of My profile,
        // as on the web.
        Rectangle {
            id: accountButton
            objectName: "accountButton"
            Layout.fillWidth: true
            implicitHeight: footer.implicitHeight + Theme.s2 * 2
            radius: 6
            color: accountHover.hovered || accountMenu.visible ? Theme.sidebarHover
                                                               : "transparent"
            readonly property string fullHandle: root.hasAccount && root.app.handle.length > 0
                                                 ? "@" + root.app.handle.replace(/^@/, "") : ""
            readonly property string accountName: root.hasAccount
                                                  ? (root.app.displayName || fullHandle)
                                                  : qsTr("Not signed in")
            readonly property string accountStatus: root.app.sessionExpired ? qsTr("Needs a new sign-in")
                                                     : root.app.signedIn ? ""
                                                     : root.app.connected ? qsTr("Reading as a guest")
                                                                          : qsTr("No server")
            readonly property string identity: [accountName, fullHandle === accountName ? "" : fullHandle]
                                               .filter(Boolean).join(" ")
            readonly property string detail: [accountName, fullHandle === accountName ? "" : fullHandle,
                                              accountStatus, root.app.syncText].filter(Boolean).join("\n")
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: root.hasAccount ? qsTr("%1, account menu").arg(identity)
                                             : qsTr("Account menu")
            Accessible.description: [accountStatus, root.app.syncText].filter(Boolean).join(", ")
            HoverHandler { id: accountHover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                // Keeps the click: in the drawer it would reach the post below.
                gesturePolicy: TapHandler.ReleaseWithinBounds
                onTapped: accountMenu.visible ? accountMenu.close() : root.openAccountMenu()
            }
            KeyboardPress { onPressed: accountMenu.visible ? accountMenu.close() : root.openAccountMenu() }
            // The compact footer may elide a long name or handle. It must
            // still be possible to read both, including for an expired account.
            ToolTip {
                id: accountTip
                objectName: "accountIdentityToolTip"
                parent: accountButton
                visible: accountHover.hovered && !accountMenu.visible
                delay: 800
                text: accountButton.detail
                width: Math.min(360, root.Window.window ? root.Window.window.width - 12 : 360)
                x: 0
                y: -height - 4
                contentItem: Text {
                    text: accountTip.text
                    textFormat: Text.PlainText
                    color: accountTip.palette.toolTipText
                    font: accountTip.font
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                id: footer
                anchors { fill: parent; margins: Theme.s2 }
                spacing: Theme.s2
                Avatar {
                    initials: root.hasAccount
                              ? root.app.displayName.substring(0, 1).toUpperCase() : "?"
                    hue: 24
                    size: 28
                    source: root.hasAccount ? root.app.avatarUrl : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        textFormat: Text.PlainText
                        text: accountButton.accountName
                        color: Theme.label
                        font.pointSize: Theme.caption
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        // 03 §5 — an expired account is still this account.
                        textFormat: Text.PlainText
                        text: root.app.signedIn ? accountButton.fullHandle : accountButton.accountStatus
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    // 08 §2 — the sync line. Against Nextcloud Social this reads
                    // "Checks every 90 seconds" rather than showing a live dot
                    // that never lights.
                    Text {
                        visible: root.app.syncText.length > 0
                        textFormat: Text.PlainText
                        text: root.app.syncText
                        color: root.app.live ? Theme.boost : Theme.tertiaryLabel
                        font.pointSize: Theme.caption * 0.9
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
                Text {
                    text: "\u2303"
                    rotation: 0
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    Accessible.ignored: true
                }
            }
        }

    }
    Component {
        id: accountItemComponent
        MenuItem {
            id: accountItem
            property var account: ({})
            checkable: true
            checked: accountItem.account.active === true
            text: Theme.plain(accountItem.account.displayName ?? "")
            Accessible.name: (accountItem.account.displayName ?? "") + " "
                             + (accountItem.account.handle ?? "")
            Accessible.description: accountItem.account.expired ? qsTr("Sign-in expired") : ""
            onTriggered: {
                if (accountItem.account.active) accountItem.checked = true
                else root.app.switchAccount(accountItem.account.accountId)
            }
            contentItem: RowLayout {
                spacing: Theme.s3
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.leftMargin: accountItem.indicator ? accountItem.indicator.width + Theme.s2 : 0
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        textFormat: Text.PlainText
                        text: accountItem.account.displayName ?? ""
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        textFormat: Text.PlainText
                        text: accountItem.account.handle ?? ""
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        visible: accountItem.account.expired === true
                        textFormat: Text.PlainText
                        text: qsTr("Sign-in expired")
                        color: Theme.destructive
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    text: accountItem.account.shortcut ?? ""
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
            }
        }
    }
    Component {
        id: againItemComponent
        MenuItem {
            id: againItem
            property var account: ({})
            text: qsTr("Sign in again as %1").arg(Theme.plain(againItem.account.displayName ?? ""))
            onTriggered: root.app.signInAgain(againItem.account.accountId)
        }
    }

    Menu {
        id: accountMenu
        // Long handles can exceed the sidebar width. Let the account rows
        // wrap inside a menu that still fits compact windows.
        width: Math.min(380, root.Window.window ? root.Window.window.width - 12 : 380)

        MenuItem {
            text: qsTr("My profile")
            enabled: root.app.signedIn
            onTriggered: root.app.openProfile(root.app.selfAccountId)
        }
        MenuItem {
            text: qsTr("Follow requests")
            enabled: root.app.signedIn
            onTriggered: root.followRequestsRequested()
        }
        MenuItem {
            text: qsTr("Your lists")
            enabled: root.app.signedIn
            onTriggered: root.choose(root.listsMode)
        }
        MenuItem {
            visible: root.app.collectionsAvailable
            height: visible ? implicitHeight : 0
            text: qsTr("Collections")
            onTriggered: root.app.showCollections()
        }
        // G62, G63 — Nextcloud Social's own.
        MenuItem {
            visible: root.app.signedIn && root.app.isNextcloud()
            height: visible ? implicitHeight : 0
            text: qsTr("Statistics")
            onTriggered: root.statisticsRequested()
        }
        MenuItem {
            visible: root.app.signedIn && root.app.isNextcloud()
            height: visible ? implicitHeight : 0
            text: qsTr("Your year")
            onTriggered: root.yearRequested()
        }
        MenuItem {
            visible: root.app.canModerate
            height: visible ? implicitHeight : 0
            text: qsTr("Moderation")
            onTriggered: root.app.showModeration()
        }
        MenuItem {
            visible: root.app.signedIn && root.app.isNextcloud()
            height: visible ? implicitHeight : 0
            text: qsTr("Bluesky")
            onTriggered: root.app.showBluesky()
        }
        // G91 — Focus, from the account menu as from the tray.
        MenuItem {
            text: desktop.focusMode ? qsTr("Turn off Focus mode") : qsTr("Turn on Focus mode")
            onTriggered: desktop.focusMode = !desktop.focusMode
        }
        MenuItem {
            text: qsTr("Settings…")
            onTriggered: root.settingsRequested()
        }
        MenuSeparator { id: accountsSeparator }

        // G04 — the accounts, the one showing checked, ⌃⌘1–9 (or
        // Ctrl+Shift+1–9) beside the first nine; an expired one says so,
        // with the way back. Built each time the menu opens, as the post
        // menu is: a hidden item would leave a gap.
        property list<MenuItem> accountItems
        onAboutToShow: {
            for (const item of accountMenu.accountItems) {
                accountMenu.removeItem(item)
                item.destroy()
            }
            const made = []
            const accounts = root.app.accounts
            for (let row = 0; row < accounts.count; ++row) {
                made.push(accountItemComponent.createObject(null, { account: accounts.get(row) }))
            }
            for (let row = 0; row < accounts.count; ++row) {
                const account = accounts.get(row)
                if (account.expired) {
                    made.push(againItemComponent.createObject(null, { account: account }))
                }
            }
            let at = 0
            while (at < accountMenu.count && accountMenu.itemAt(at) !== accountsSeparator) ++at
            for (let i = 0; i < made.length; ++i) {
                accountMenu.insertItem(at + 1 + i, made[i])
            }
            accountMenu.accountItems = made
        }

        MenuItem {
            text: root.hasAccount ? qsTr("Add account…") : qsTr("Sign in…")
            enabled: !root.app.signingIn
            onTriggered: root.hasAccount || !root.app.connected ? root.app.addAccount()
                                                                : root.app.signIn()
        }
        MenuItem {
            text: qsTr("Use another server")
            visible: root.app.connected && !root.hasAccount
            height: visible ? implicitHeight : 0
            onTriggered: root.app.disconnectFromServer()
        }
        MenuSeparator { visible: root.hasAccount }
        MenuItem {
            text: qsTr("Sign out…")
            visible: root.hasAccount
            height: visible ? implicitHeight : 0
            onTriggered: root.signOutRequested()
        }
    }
}
