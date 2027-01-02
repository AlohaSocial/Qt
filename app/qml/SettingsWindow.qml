// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §10 — Settings, and the two places this app has to be honest in public:
// the Sync section, which says plainly that Nextcloud Social has no live
// updates and no push, and the Privacy section, which shows 10 §5's statement
// verbatim rather than paraphrasing it.
Window {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    width: 820
    height: 640
    minimumWidth: 460
    minimumHeight: 420
    title: qsTr("Settings")
    color: Theme.background

    /// The settings, held once as a typed member of the window.
    readonly property var prefs: settings
    /// Batch 4 — the tray, the login item, notification availability.
    readonly property var presence: desktop

    function open() { root.show(); root.raise(); root.requestActivate() }
    property alias searchText: settingsSearch.text
    AboutServer { id: aboutServerWindow }
    /// G85 — Help → About Aloha Social opens Settings on its About page.
    readonly property var pageNames: ["accounts", "appearance", "reading", "posting", "feeds", "sync",
                                      "notifications", "desktop", "server", "filters", "safety",
                                      "nextcloud", "privacy", "storage", "about"]
    function openPage(name: string) {
        const index = pageNames.indexOf(name)
        if (index >= 0) tabs.currentIndex = index
        open()
    }

    // G86 — Search settings: every label, switch and hint a page shows, read
    // from the pages themselves, so it is always in step and in the person's
    // language.
    property var pageText: []
    function collectText(item, out) {
        if (!item) return
        if (typeof item.text === "string" && item.text.length > 0 && item.visible !== false) out.push(item.text)
        if (typeof item.placeholderText === "string" && item.placeholderText.length > 0) out.push(item.placeholderText)
        if (item.model && typeof item.model === "object" && typeof item.model.length === "number") {
            for (const m of item.model) if (typeof m === "string") out.push(m)
        }
        const kids = item.children || []
        for (let i = 0; i < kids.length; ++i) collectText(kids[i], out)
        if (item.contentItem && item.contentItem !== item) collectText(item.contentItem, out)
    }
    function pageMatches(index: int, query: string): bool {
        if (query.length === 0) return true
        const q = query.toLowerCase()
        if (tabs.model[index].title.toLowerCase().indexOf(q) >= 0) return true
        if (pageText.length === 0) {
            const all = []
            for (let i = 0; i < pages.children.length; ++i) {
                const out = []
                collectText(pages.children[i], out)
                all.push(out.join("\n").toLowerCase())
            }
            pageText = all
        }
        return (pageText[index] || "").indexOf(q) >= 0
    }
    /// "07:00" — whole hours, as quiet hours are kept.
    function hourText(hour: int): string {
        return (hour < 10 ? "0" : "") + hour + ":00"
    }
    readonly property var hours: Array.from({ length: 24 }, (_, h) => root.hourText(h))

    /// 05 §10 / §12 — session.breakReminderPreference, handed in by Main.qml
    /// like the other context objects are held: typed, once.
    property var breakReminder: null
    /// G04 — the session, for Settings → Accounts.
    property var app: null

    // A break-reminder length changed on another device shows up here.
    onVisibleChanged: {
        if (visible && root.breakReminder !== null) {
            root.breakReminder.refresh()
        }
    }

    // 05 §2 — sections down the side, as GNOME's Preferences, Plasma's
    // System Settings and Windows' Settings all lay them out; a tab bar
    // cannot hold twelve. `tabs.currentIndex` picks the page.
    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 188
            color: Theme.sidebarFill
            TextField {
                id: settingsSearch
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s2 }
                placeholderText: qsTr("Search settings")
                Accessible.name: qsTr("Search settings")
                onTextChanged: {
                    if (!root.pageMatches(tabs.currentIndex, text.trim())) {
                        for (let i = 0; i < tabs.count; ++i) {
                            if (root.pageMatches(i, text.trim())) { tabs.currentIndex = i; break }
                        }
                    }
                }
                Keys.onDownPressed: tabs.forceActiveFocus()
            }
            Text {
                anchors { left: parent.left; right: parent.right; top: settingsSearch.bottom; margins: Theme.s3 }
                visible: settingsSearch.text.trim().length > 0
                         && !Array.from({ length: tabs.count }, (_, i) => root.pageMatches(i, settingsSearch.text.trim()))
                                 .some(m => m)
                text: qsTr("No settings match.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            ListView {
                id: tabs
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                          top: settingsSearch.bottom; margins: Theme.s2 }
                clip: true
                spacing: 2
                currentIndex: 0
                model: [
                    { title: qsTr("Accounts"), icon: "people" },
                    { title: qsTr("Appearance"), icon: "eye" },
                    { title: qsTr("Reading"), icon: "news" },
                    { title: qsTr("Posting"), icon: "compose" },
                    { title: qsTr("Feeds"), icon: "home" },
                    { title: qsTr("Sync"), icon: "refresh" },
                    { title: qsTr("Notifications"), icon: "activities" },
                    { title: qsTr("Desktop"), icon: "sidebar" },
                    { title: qsTr("Server"), icon: "globe" },
                    { title: qsTr("Filters"), icon: "filter" },
                    { title: qsTr("Safety"), icon: "block" },
                    { title: qsTr("Nextcloud"), icon: "globe" },
                    { title: qsTr("Privacy"), icon: "lock" },
                    { title: qsTr("Storage"), icon: "download" },
                    { title: qsTr("About"), icon: "info" }
                ]
                activeFocusOnTab: true
                // Up and Down go past the sections the search left out.
                function step(by) {
                    for (let i = tabs.currentIndex + by; i >= 0 && i < tabs.count; i += by) {
                        if (root.pageMatches(i, settingsSearch.text.trim())) { tabs.currentIndex = i; return }
                    }
                }
                Keys.onUpPressed: tabs.step(-1)
                Keys.onDownPressed: tabs.step(1)
                Accessible.role: Accessible.PageTabList
                delegate: Rectangle {
                    id: section
                    required property var modelData
                    required property int index
                    readonly property bool selected: ListView.isCurrentItem
                    readonly property bool matches: root.pageMatches(section.index, settingsSearch.text.trim())
                    width: ListView.view.width
                    height: matches ? Theme.sidebarRowHeight : 0
                    visible: matches
                    radius: Theme.sidebarRowRadius
                    color: section.selected ? Theme.sidebarSelected
                         : sectionHover.hovered ? Theme.sidebarHover : "transparent"
                    border.width: Theme.breeze && (section.selected || sectionHover.hovered) ? 1 : 0
                    border.color: section.selected ? Theme.sidebarSelectionBorder : Theme.sidebarHoverBorder
                    Rectangle {
                        visible: Theme.sidebarAccentBar && section.selected
                        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                        width: 3; height: 16; radius: 1.5
                        color: Theme.accent
                    }
                    HoverHandler { id: sectionHover }
                    TapHandler { onTapped: tabs.currentIndex = section.index }
                    Accessible.onPressAction: tabs.currentIndex = section.index
                    // The list has the keyboard, and the arrows choose.
                    Rectangle {
                        anchors.fill: parent
                        visible: section.selected && tabs.activeFocus
                        radius: section.radius
                        color: "transparent"
                        border.width: 2
                        border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
                    }
                    Accessible.role: Accessible.PageTab
                    Accessible.name: section.modelData.title
                    Accessible.checked: section.selected
                    RowLayout {
                        anchors { fill: parent; leftMargin: Theme.s3; rightMargin: Theme.s2 }
                        spacing: Theme.s2
                        Icon { name: section.modelData.icon; size: 16
                               color: section.selected && Theme.sidebarAccentIcon ? Theme.accent : Theme.label }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: section.modelData.title
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.weight: section.selected && Theme.sidebarSelectionBold ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.separator }

        StackLayout {
            id: pages
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            // -- Accounts (G04) ----------------------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsLabel { text: qsTr("Accounts on this computer") }
                    Repeater {
                        model: root.app ? root.app.accounts : null
                        delegate: Rectangle {
                            id: accountRow
                            required property string accountId
                            required property string displayName
                            required property string handle
                            required property string avatarUrl
                            required property string avatarInitials
                            required property int avatarHue
                            required property bool active
                            required property bool expired
                            required property string shortcut
                            Layout.fillWidth: true
                            implicitHeight: accountLine.implicitHeight + Theme.s2 * 2
                            radius: Theme.radius
                            color: accountRow.active ? Theme.surface : "transparent"
                            RowLayout {
                                id: accountLine
                                anchors { fill: parent; margins: Theme.s2 }
                                spacing: Theme.s3
                                Avatar {
                                    initials: accountRow.avatarInitials
                                    hue: accountRow.avatarHue
                                    source: accountRow.avatarUrl
                                    size: 32
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: accountRow.displayName
                                        color: Theme.label
                                        font.pointSize: Theme.footnote
                                        font.bold: accountRow.active
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: accountRow.expired
                                              ? qsTr("%1 · Sign-in expired").arg(accountRow.handle)
                                              : accountRow.handle
                                        color: accountRow.expired ? Theme.destructive
                                                                  : Theme.tertiaryLabel
                                        font.pointSize: Theme.caption
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    visible: accountRow.shortcut.length > 0
                                    textFormat: Text.PlainText
                                    text: accountRow.shortcut
                                    color: Theme.tertiaryLabel
                                    font.pointSize: Theme.caption
                                }
                                Button {
                                    visible: accountRow.expired
                                    flat: true
                                    text: qsTr("Sign in again")
                                    onClicked: root.app.signInAgain(accountRow.accountId)
                                }
                                Button {
                                    visible: !accountRow.active
                                    flat: true
                                    text: qsTr("Switch")
                                    onClicked: root.app.switchAccount(accountRow.accountId)
                                }
                                Text {
                                    visible: accountRow.active
                                    text: qsTr("Showing")
                                    color: Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                }
                                Button {
                                    flat: true
                                    text: qsTr("Sign out…")
                                    onClicked: {
                                        removeConfirm.accountId = accountRow.accountId
                                        removeConfirm.handle = accountRow.handle
                                        removeConfirm.open()
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        visible: root.app !== null && root.app.accounts.count === 0
                        text: qsTr("No account yet.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                    }
                    Button {
                        text: qsTr("Add account…")
                        enabled: root.app !== null && !root.app.signingIn
                        onClicked: root.app.addAccount()
                    }
                    SettingsHint {
                        text: qsTr("Each account keeps its own feeds, settings and "
                                   + "notifications. Switching shows what it had at once, "
                                   + "then catches up.")
                    }
                }
            }

            // -- Appearance -------------------------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsLabel { text: qsTr("Text size") }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s3
                        Slider {
                            id: scaleSlider
                            Layout.fillWidth: true
                            from: 0.8
                            to: 2.0
                            stepSize: 0.05
                            value: root.prefs.textScale
                            onMoved: root.prefs.textScale = value
                            Accessible.name: qsTr("Text size")
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: Math.round(root.prefs.textScale * 100) + "%"
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                        }
                    }
                    // 12 §3 — this is the Dynamic Type stand-in Qt does not
                    // provide, so it is worth saying what it does.
                    SettingsHint {
                        text: qsTr("Scales every text style in the app. The "
                                   + "three-column layout collapses to two "
                                   + "and then one as text grows.")
                    }

                    SettingsSeparator {}

                    SettingsLabel { text: qsTr("Colour scheme") }
                    ComboBox {
                        Accessible.name: qsTr("Colour scheme")
                        Layout.fillWidth: true
                        model: [qsTr("Follow the system"), qsTr("Light"),
                                qsTr("Dark")]
                        currentIndex: root.prefs.colourScheme === "light" ? 1
                                    : root.prefs.colourScheme === "dark" ? 2 : 0
                        onActivated: (index) => root.prefs.colourScheme =
                            index === 1 ? "light" : index === 2 ? "dark" : "system"
                    }

                    // G81 — Apple's themes, over whichever scheme is showing.
                    SettingsLabel { text: qsTr("Theme") }
                    ComboBox {
                        id: themeBox
                        Layout.fillWidth: true
                        readonly property var keys: ["standard", "warm", "highContrast", "dim", "black"]
                        model: [qsTr("Standard"), qsTr("Warm"), qsTr("High contrast"),
                                qsTr("Dim (dark only)"), qsTr("Black (dark only)")]
                        currentIndex: Math.max(0, keys.indexOf(root.prefs.themeVariant))
                        onActivated: (index) => root.prefs.themeVariant = keys[index]
                        Accessible.name: qsTr("Theme")
                    }
                    SettingsHint {
                        text: qsTr("High contrast raises all text to 7:1 against its background. "
                                   + "Dim and Black change dark mode only.")
                    }

                    SettingsLabel { text: qsTr("Density") }
                    ComboBox {
                        Layout.fillWidth: true
                        readonly property var keys: ["compact", "comfortable", "spacious"]
                        model: [qsTr("Compact"), qsTr("Comfortable"), qsTr("Spacious")]
                        currentIndex: Math.max(0, keys.indexOf(root.prefs.density))
                        onActivated: (index) => root.prefs.density = keys[index]
                        Accessible.name: qsTr("Density")
                    }
                    SettingsLabel { text: qsTr("Reading column") }
                    ComboBox {
                        Layout.fillWidth: true
                        readonly property var keys: ["narrow", "medium", "wide"]
                        model: [qsTr("Narrow"), qsTr("Medium"), qsTr("Wide")]
                        currentIndex: Math.max(0, keys.indexOf(root.prefs.readingWidth))
                        onActivated: (index) => root.prefs.readingWidth = keys[index]
                        Accessible.name: qsTr("Reading column")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Serif body text")
                        checked: root.prefs.serifBody
                        onToggled: root.prefs.serifBody = checked
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show the numbers")
                        checked: root.prefs.showCounts
                        onToggled: root.prefs.showCounts = checked
                    }
                    SettingsHint {
                        text: qsTr("How many favorites, boosts, replies and followers there are. "
                                   + "On a Nextcloud server this follows you to every app.")
                    }

                    SettingsSeparator {}

                    SettingsCheckBox {
                        id: focusModeChoice
                        Layout.fillWidth: true
                        text: qsTr("Focus mode (reduce distractions)")
                        checked: root.presence.focusMode
                        onToggled: root.presence.focusMode = checked
                        Accessible.description: focusModeHint.text
                    }
                    SettingsHint {
                        id: focusModeHint
                        text: qsTr("Hides counts, boosted posts and trends, and pauses desktop notifications. "
                                   + "Only affects this app; your saved preferences and other apps stay unchanged.")
                    }

                    SettingsSeparator {}

                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Reduce motion")
                        checked: root.prefs.reduceMotion
                        onToggled: root.prefs.reduceMotion = checked
                    }
                    SettingsHint {
                        text: qsTr("Removes transitions and stops Shorts "
                                   + "advancing on their own.")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Play sounds")
                        checked: root.prefs.playSounds
                        onToggled: root.prefs.playSounds = checked
                    }
                    SettingsHint {
                        text: qsTr("A soft tick when you favorite or boost, and a short note when a post goes out.")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Play the next short when one ends")
                        checked: root.prefs.autoAdvanceShorts
                        onToggled: root.prefs.autoAdvanceShorts = checked
                    }
                }
            }

            // -- Reading ----------------------------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Open where I left off")
                        checked: root.prefs.restorePlace
                        onToggled: root.prefs.restorePlace = checked
                    }
                    SettingsHint {
                        text: qsTr("At launch, the feed, the open post and your place in My Feed come back.")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Always expand content warnings")
                        checked: root.prefs.alwaysExpandContentWarnings
                        onToggled: root.prefs.alwaysExpandContentWarnings = checked
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Always show sensitive media")
                        checked: root.prefs.alwaysShowSensitiveMedia
                        onToggled: root.prefs.alwaysShowSensitiveMedia = checked
                    }
                    SettingsHint {
                        text: qsTr("This is a reading preference only. It does "
                                   + "not change how your own posts are marked.")
                    }

                    SettingsSeparator {}

                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Play videos automatically")
                        checked: root.prefs.autoplayVideo
                        onToggled: root.prefs.autoplayVideo = checked
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Ask before boosting")
                        checked: root.prefs.confirmBeforeBoosting
                        onToggled: root.prefs.confirmBeforeBoosting = checked
                    }

                    SettingsSeparator {}

                    // 05 §10 / §12 — each person's own choice, kept on their
                    // server where it can be and on this device otherwise.
                    Loader {
                        Layout.fillWidth: true
                        active: root.breakReminder !== null
                        visible: active
                        sourceComponent: BreakReminderSetting {
                            preference: root.breakReminder
                        }
                    }

                    SettingsSeparator {}

                    // 10 §3 — hidden entirely, not shown disabled: this is
                    // the administrator's decision and there is nothing the
                    // reader can do about it.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        visible: root.prefs.translationAvailable

                        SettingsLabel { text: qsTr("Translation") }
                        SettingsCheckBox {
                            Layout.fillWidth: true
                            text: qsTr("Offer to translate posts")
                            checked: root.prefs.translationEnabled
                            onToggled: root.prefs.translationEnabled = checked
                        }
                        SettingsHint {
                            text: qsTr("Translation runs on your server, using "
                                       + "the provider your administrator "
                                       + "chose. See Privacy.")
                        }
                    }
                }
            }

            // -- Posting. G82 — per account; the server's own preferences
            // are the defaults until something is chosen here.
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsLabel { text: qsTr("Who sees new posts") }
                    ComboBox {
                        Layout.preferredWidth: 220
                        model: [qsTr("Public"), qsTr("Unlisted"), qsTr("Followers"),
                                qsTr("Direct message")]
                        property var codes: ["public", "unlisted", "private", "direct"]
                        currentIndex: codes.indexOf(root.prefs.defaultVisibility)
                        onActivated: (i) => root.prefs.defaultVisibility = codes[i]
                        Accessible.name: qsTr("Who sees new posts")
                    }
                    SettingsLabel { text: qsTr("New posts are written in") }
                    ComboBox {
                        Layout.preferredWidth: 280
                        model: composer.languages
                        textRole: "name"
                        valueRole: "code"
                        currentIndex: indexOfValue(root.prefs.defaultLanguage)
                        onActivated: root.prefs.defaultLanguage = currentValue
                        Accessible.name: qsTr("New posts are written in")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Mark media as sensitive by default")
                        checked: root.prefs.defaultSensitive
                        onToggled: root.prefs.defaultSensitive = checked
                    }
                    SettingsSeparator {}
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Warn about missing descriptions")
                        checked: root.prefs.warnMissingDescriptions
                        onToggled: root.prefs.warnMissingDescriptions = checked
                    }
                    SettingsHint {
                        text: qsTr("Before posting media without a description, ask whether to "
                                   + "add one. Descriptions are how people using a screen reader "
                                   + "know what a picture shows.")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Ask before posting")
                        checked: root.prefs.askBeforePosting
                        onToggled: root.prefs.askBeforePosting = checked
                    }
                    SettingsSeparator {}
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Start videos muted")
                        checked: root.prefs.startMuted
                        onToggled: root.prefs.startMuted = checked
                    }
                }
            }

            // -- Feeds. G83, G16, G14 — per account. ------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsLabel { text: qsTr("Feeds") }
                    Repeater {
                        model: root.prefs.feedChoices
                        delegate: SettingsCheckBox {
                            id: feedChoice
                            required property var modelData
                            Layout.fillWidth: true
                            text: feedChoice.modelData.name
                            checked: feedChoice.modelData.enabled
                            // The last feed left stays: there would be
                            // nothing to read.
                            enabled: !feedChoice.modelData.enabled
                                     || root.prefs.enabledFeeds.length > 1
                            onToggled: root.prefs.setFeedEnabled(feedChoice.modelData.key,
                                                                 feedChoice.checked)
                            ToolTip.visible: feedChoice.hovered
                            ToolTip.delay: 600
                            ToolTip.text: feedChoice.modelData.description
                            Accessible.description: feedChoice.modelData.description
                        }
                    }
                    SettingsHint {
                        text: qsTr("Each feed is its own screen. Only what this server "
                                   + "can source is offered.")
                    }
                    Button {
                        visible: session.pages.available
                        text: qsTr("For you settings")
                        flat: true
                        onClicked: session.pages.open("interests")
                    }

                    SettingsSeparator {}

                    SettingsLabel { text: qsTr("My Feed") }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show boosts")
                        checked: root.prefs.showBoosts
                        onToggled: root.prefs.showBoosts = checked
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show replies")
                        checked: root.prefs.showReplies
                        onToggled: root.prefs.showReplies = checked
                    }
                    SettingsHint {
                        text: qsTr("Replies in a thread by its author, and replies to "
                                   + "you, always show.")
                    }
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Hold new posts behind a button")
                        checked: root.prefs.holdNewPosts
                        onToggled: root.prefs.holdNewPosts = checked
                    }
                    SettingsHint {
                        text: qsTr("Off, new posts join the timeline as they arrive, "
                                   + "without moving what you read.")
                    }
                }
            }

            // -- Sync. 08 §2 — the honest page. -----------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s3

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: syncText.implicitHeight + Theme.s4 * 2
                        radius: 6
                        color: Theme.surfaceRaised
                        Text {
                            id: syncText
                            anchors { fill: parent; margins: Theme.s4 }
                            textFormat: Text.PlainText
                            text: root.prefs.syncSummary
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                    }

                    SettingsLabel { text: qsTr("Check for new posts every") }
                    ComboBox {
                        Accessible.name: qsTr("Check for new posts every")
                        Layout.fillWidth: true
                        textRole: "label"
                        valueRole: "seconds"
                        model: [
                            { label: qsTr("30 seconds"), seconds: 30 },
                            { label: qsTr("1 minute"),   seconds: 60 },
                            { label: qsTr("90 seconds"), seconds: 90 },
                            { label: qsTr("3 minutes"),  seconds: 180 },
                            { label: qsTr("5 minutes"),  seconds: 300 }
                        ]
                        Component.onCompleted:
                            currentIndex = indexOfValue(root.prefs.pollIntervalSeconds)
                        onActivated: root.prefs.pollIntervalSeconds = currentValue
                    }
                    SettingsHint {
                        text: qsTr("A shorter interval uses more of your "
                                   + "server's rate limit. 90 seconds is what "
                                   + "the phone app uses.")
                    }
                }
            }

            // -- Notifications. G65, 08 §5. ---------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsCheckBox {
                        id: showNotifications
                        Layout.fillWidth: true
                        text: qsTr("Show desktop notifications")
                        checked: root.prefs.desktopNotifications
                        onToggled: root.prefs.desktopNotifications = checked
                    }
                    // 08 §6 — the honest sentence: there is no push.
                    SettingsHint {
                        text: qsTr("Shown while Aloha Social is running. Nothing arrives "
                                   + "while it is closed; see Desktop for opening it at "
                                   + "login.")
                    }
                    SettingsHint {
                        visible: !root.presence.notificationsAvailable
                        text: root.presence.notificationsUnavailableReason
                    }

                    SettingsLabel { text: qsTr("Tell me about") }
                    Repeater {
                        model: root.prefs.notificationKinds
                        delegate: SettingsCheckBox {
                            id: kindChoice
                            required property var modelData
                            Layout.fillWidth: true
                            enabled: showNotifications.checked
                            text: kindChoice.modelData.name
                            checked: kindChoice.modelData.enabled
                            onToggled: root.prefs.setNotificationKindEnabled(
                                           kindChoice.modelData.key, kindChoice.checked)
                        }
                    }

                    SettingsSeparator {}

                    // As they arrive, or together. 08 §8.
                    NotificationDeliverySettings {
                        Layout.fillWidth: true
                        prefs: root.prefs
                        hours: root.hours
                        enabled: showNotifications.checked
                    }

                    SettingsSeparator {}

                    SettingsCheckBox {
                        id: quiet
                        Layout.fillWidth: true
                        text: qsTr("Quiet hours")
                        checked: root.prefs.quietHours
                        onToggled: root.prefs.quietHours = checked
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        enabled: quiet.checked
                        spacing: Theme.s2
                        Text {
                            text: qsTr("From")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.footnote
                        }
                        ComboBox {
                            model: root.hours
                            currentIndex: root.prefs.quietFrom
                            onActivated: (index) => root.prefs.quietFrom = index
                            Accessible.name: qsTr("Quiet hours start")
                        }
                        Text {
                            text: qsTr("to")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.footnote
                        }
                        ComboBox {
                            model: root.hours
                            currentIndex: root.prefs.quietTo
                            onActivated: (index) => root.prefs.quietTo = index
                            Accessible.name: qsTr("Quiet hours end")
                        }
                        Item { Layout.fillWidth: true }
                    }
                    SettingsHint {
                        text: qsTr("Nothing is shown from %1 to %2. What arrives then is "
                                   + "shown when they end, if it is still unread. The badge "
                                   + "still counts.")
                                  .arg(root.hourText(root.prefs.quietFrom))
                                  .arg(root.hourText(root.prefs.quietTo))
                    }

                    SettingsSeparator {}

                    // Android's pause, an hour at a time, as the tray offers it.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        Text {
                            Layout.fillWidth: true
                            visible: root.presence.paused
                            textFormat: Text.PlainText
                            text: root.presence.pausedText
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                        Button {
                            text: root.presence.paused ? qsTr("Resume now")
                                                       : qsTr("Pause notifications for an hour")
                            flat: true
                            font.pointSize: Theme.footnote
                            onClicked: root.presence.paused ? root.presence.resumeNotifications()
                                                            : root.presence.pauseForAnHour()
                        }
                        Item { Layout.fillWidth: !root.presence.paused }
                    }
                }
            }

            // -- Desktop. G66, G116, 09 §4–§5. ------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        visible: root.presence.trayAvailable
                        SettingsCheckBox {
                            id: trayShown
                            Layout.fillWidth: true
                            text: root.presence.trayStyle === "menuBar"
                                  ? qsTr("Show in menu bar") : qsTr("Show in the system tray")
                            checked: root.presence.trayShown
                            onToggled: root.presence.trayShown = checked
                        }
                        SettingsHint {
                            text: qsTr("The unread count, your newest activities and New "
                                       + "Post, from anywhere.")
                        }
                        SettingsCheckBox {
                            Layout.fillWidth: true
                            visible: !root.presence.closingKeepsRunning
                            enabled: trayShown.checked
                            text: qsTr("Keep running in the tray when the window is closed")
                            checked: root.presence.closeToTray
                            onToggled: root.presence.closeToTray = checked
                        }
                        SettingsHint {
                            visible: !root.presence.closingKeepsRunning
                            text: qsTr("Aloha Social keeps checking, so notifications arrive. "
                                       + "Quit it from the tray icon's menu.")
                        }
                    }
                    // 09 §3 — GNOME without an extension: said, not offered.
                    SettingsHint {
                        visible: !root.presence.trayAvailable
                                 && !root.presence.closingKeepsRunning
                        text: qsTr("This desktop has no system tray, so Aloha Social "
                                   + "cannot keep an icon there.")
                    }
                    SettingsHint {
                        visible: root.presence.closingKeepsRunning
                        text: qsTr("Closing the last window keeps Aloha Social running, so "
                                   + "notifications keep coming. Quit it with ⌘Q.")
                    }

                    SettingsSeparator {}

                    // G115 — New Post from anywhere.
                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("New post from anywhere with %1").arg(root.presence.globalShortcutKey)
                        visible: root.presence.globalShortcutAvailable
                        checked: root.presence.globalShortcut
                        onToggled: root.presence.globalShortcut = checked
                    }
                    SettingsHint {
                        visible: root.presence.globalShortcutAvailable
                        text: root.presence.globalShortcutRefused
                              ? (Qt.platform.os === "linux"
                                 ? qsTr("Your desktop did not set the shortcut up. Switch this off and on again to be asked once more.")
                                 : qsTr("Another app already uses this shortcut."))
                              : Qt.platform.os === "osx"
                                ? qsTr("Selected text in any app can also be sent here: Services → Post to Aloha Social.")
                                : Qt.platform.os === "linux"
                                  ? qsTr("Your desktop asks once and may let you pick another key.")
                                  : qsTr("Works while Aloha Social is running, also in the tray.")
                    }

                    SettingsSeparator {}

                    SettingsCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Open at login")
                        enabled: root.presence.startAtLoginAvailable
                        checked: root.presence.startAtLogin
                        onToggled: root.presence.startAtLogin = checked
                    }
                    SettingsHint {
                        text: root.presence.startAtLoginAvailable
                              ? qsTr("Aloha Social starts when you log in, so notifications "
                                     + "arrive without opening it first.")
                                + (!root.presence.closingKeepsRunning && root.presence.trayShown
                                   ? " " + qsTr("It starts in the tray, without a window.")
                                   : "")
                              : root.presence.startAtLoginReason
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.presence.startAtLoginNeedsApproval
                        spacing: Theme.s2
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Allow Aloha Social in Login Items to finish.")
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                        Button {
                            text: qsTr("Open Login Items…")
                            flat: true
                            onClicked: root.presence.openLoginItems()
                        }
                    }
                    SettingsHint {
                        visible: root.presence.startAtLoginError.length > 0
                        text: root.presence.startAtLoginError
                    }
                }
            }

            // -- Server. 02 §3 made visible. --------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    SettingsLabel { text: qsTr("Software") }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.prefs.serverSoftware
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    SettingsLabel { text: qsTr("API base") }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.prefs.apiBase
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.WrapAnywhere
                    }

                    SettingsSeparator {}

                    Button {
                        text: qsTr("About This Server…")
                        enabled: session.connected
                        onClicked: aboutServerWindow.open()
                    }

                    SettingsSeparator {}

                    SettingsLabel { text: qsTr("What this server supports") }
                    SettingsHint {
                        text: qsTr("Aloha treats anything it cannot detect as "
                                   + "absent, and works with every one of "
                                   + "these switched off.")
                    }

                    Repeater {
                        model: root.prefs.capabilityRows
                        delegate: RowLayout {
                            id: capability
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.s2
                            Text {
                                textFormat: Text.PlainText
                                text: capability.modelData.present ? "✓" : "—"
                                color: capability.modelData.present ? Theme.boost
                                                         : Theme.tertiaryLabel
                                font.pointSize: Theme.footnote
                                Layout.preferredWidth: 16
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: capability.modelData.name
                                    color: capability.modelData.present ? Theme.label
                                                             : Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: capability.modelData.note.length > 0
                                    textFormat: Text.PlainText
                                    text: capability.modelData.note
                                    color: Theme.tertiaryLabel
                                    font.pointSize: Theme.caption * 0.92
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }
            }

            // -- Filters. G78 — kept on the server, applied in every list. --
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    SettingsHint {
                        text: qsTr("A filter folds or hides posts containing its words, "
                                   + "in the places you choose. Filters are kept on your "
                                   + "server and apply in every app.")
                    }
                    Repeater {
                        model: session.filters.filters
                        delegate: RowLayout {
                            id: filterRow
                            required property var modelData
                            Layout.fillWidth: true
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    textFormat: Text.PlainText
                                    text: filterRow.modelData.title
                                    color: Theme.label
                                    font.pointSize: Theme.footnote
                                    font.bold: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: [filterRow.modelData.action === "hide" ? qsTr("Hide") : qsTr("Warn"),
                                           filterRow.modelData.keywords.map((k) => k.keyword).join(", "),
                                           filterRow.modelData.postCount > 0
                                               ? qsTr("%n post(s)", "", filterRow.modelData.postCount) : ""]
                                          .filter((t) => t.length > 0).join(" · ")
                                    color: Theme.tertiaryLabel
                                    font.pointSize: Theme.caption
                                    elide: Text.ElideRight
                                }
                            }
                            Button { text: qsTr("Edit"); flat: true
                                     onClicked: filterEditor.openFor(filterRow.modelData) }
                            Button { text: qsTr("Delete"); flat: true
                                     onClicked: {
                                         const id = filterRow.modelData.id
                                         confirm.ask(qsTr("Delete the filter “%1”?").arg(filterRow.modelData.title),
                                                     qsTr("What it hid is shown again. The filter can't be brought back."),
                                                     qsTr("Delete"), () => session.filters.remove(id))
                                     } }
                        }
                    }
                    Button {
                        text: qsTr("New filter…")
                        enabled: session.signedIn
                        onClicked: filterEditor.openFor(null)
                    }
                }
            }

            // -- Safety. G92, G69 — who is blocked or muted, which servers,
            // and who may notify you.
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Component.onCompleted: {
                        session.moderation.loadBlocked()
                        session.moderation.loadMuted()
                        session.moderation.loadBlockedDomains()
                    }

                    SettingsLabel { text: qsTr("Blocked accounts") }
                    Text {
                        visible: session.moderation.blocked.count === 0
                        text: qsTr("No one.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                    }
                    Repeater {
                        model: session.moderation.blocked
                        delegate: RowLayout {
                            required property int index
                            required property string displayName
                            required property string handle
                            required property bool blocking
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: displayName + "  " + handle
                                   color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                            Button { text: blocking ? qsTr("Unblock") : qsTr("Block"); flat: true
                                     onClicked: session.moderation.blocked.toggleBlock(index) }
                        }
                    }
                    SettingsSeparator {}
                    SettingsLabel { text: qsTr("Muted accounts") }
                    Text {
                        visible: session.moderation.muted.count === 0
                        text: qsTr("No one.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                    }
                    Repeater {
                        model: session.moderation.muted
                        delegate: RowLayout {
                            required property int index
                            required property string displayName
                            required property string handle
                            required property bool muting
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: displayName + "  " + handle
                                   color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                            Button { text: muting ? qsTr("Unmute") : qsTr("Mute"); flat: true
                                     onClicked: session.moderation.muted.toggleMute(index) }
                        }
                    }
                    SettingsSeparator {}
                    SettingsLabel { text: qsTr("Blocked servers") }
                    Repeater {
                        model: session.moderation.blockedDomains
                        delegate: RowLayout {
                            required property string modelData
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData; color: Theme.label
                                   font.pointSize: Theme.footnote }
                            Button { text: qsTr("Unblock"); flat: true
                                     onClicked: session.moderation.unblockDomain(modelData) }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { id: domainField; Layout.fillWidth: true
                                    Accessible.name: placeholderText
                                    placeholderText: qsTr("example.social") }
                        Button { text: qsTr("Block server"); enabled: domainField.text.trim().length > 0
                                 onClicked: {
                                     const host = domainField.text.trim()
                                     confirm.ask(qsTr("Block everyone on %1?").arg(host),
                                                 qsTr("Nothing from a blocked server reaches you, and your followers there are removed."),
                                                 qsTr("Block server"),
                                                 () => { session.moderation.blockDomain(host); domainField.clear() })
                                 } }
                    }
                    SettingsHint {
                        text: qsTr("Nothing from a blocked server reaches you, and your "
                                   + "followers there are removed.")
                    }

                    SettingsSeparator { visible: session.notificationPolicy.available }
                    SettingsLabel {
                        visible: session.notificationPolicy.available
                        text: qsTr("Notifications from people…")
                    }
                    Repeater {
                        model: session.notificationPolicy.available ? [
                            { key: "for_not_following", label: qsTr("You don't follow") },
                            { key: "for_not_followers", label: qsTr("Who don't follow you") },
                            { key: "for_new_accounts", label: qsTr("With new accounts") },
                            { key: "for_private_mentions", label: qsTr("Mentioning you privately, unasked") },
                            { key: "for_limited_accounts", label: qsTr("Limited by your server's moderators") }
                        ] : []
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.label; color: Theme.label
                                   font.pointSize: Theme.footnote; wrapMode: Text.Wrap }
                            ComboBox {
                                Layout.preferredWidth: 160
                                readonly property var codes: ["accept", "filter", "drop"]
                                model: [qsTr("Accept"), qsTr("Filter"), qsTr("Ignore")]
                                currentIndex: Math.max(0, codes.indexOf(
                                    session.notificationPolicy.policy[modelData.key]))
                                onActivated: (i) => session.notificationPolicy.setPolicyValue(
                                                 modelData.key, codes[i])
                                Accessible.name: modelData.label
                            }
                        }
                    }
                    SettingsHint {
                        visible: session.notificationPolicy.available
                        text: qsTr("Filtered notifications wait under Activities. On Nextcloud "
                                   + "Social, Ignore works as Filter.")
                    }
                    AllowedSenders {
                        visible: session.pages.available && session.notificationPolicy.available
                    }
                }
            }

            // -- Nextcloud. Batch 11. --------------------------------------
            SettingsPage {
                NextcloudSettings { Layout.fillWidth: true }
            }

            // -- Privacy. 10 §5, verbatim. ----------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s3

                    SettingsLabel { text: qsTr("AI and your words") }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.prefs.privacyStatement
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                        lineHeight: 1.3
                    }

                    SettingsSeparator {}

                    SettingsLabel { text: qsTr("Where your sign-in is kept") }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: session.credentialStore
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
            }

            // -- Storage. G84 -------------------------------------------------
            SettingsPage {
                id: storagePage
                property var usage: ({ posts: 0, images: 0 })
                function refresh() { usage = session.storageUsage() }
                function size(bytes) {
                    if (bytes < 1024 * 1024) return qsTr("%1 KB").arg(Math.max(0, Math.round(bytes / 1024)))
                    return qsTr("%1 MB").arg((bytes / 1024 / 1024).toLocaleString(Qt.locale(), "f", 1))
                }
                onVisibleChanged: if (visible) refresh()
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    SettingsLabel { text: qsTr("Posts and activities kept to open quickly") }
                    Text { textFormat: Text.PlainText; text: storagePage.size(storagePage.usage.posts); color: Theme.label; font.pointSize: Theme.footnote }
                    SettingsLabel { text: qsTr("Pictures and previews") }
                    Text { textFormat: Text.PlainText; text: storagePage.size(storagePage.usage.images); color: Theme.label; font.pointSize: Theme.footnote }
                    SettingsHint {
                        text: qsTr("Both are copies of what is on your server. Clearing them frees the space; "
                                   + "accounts, drafts and settings stay. Pictures are kept up to 300 MB.")
                    }
                    Button {
                        text: qsTr("Clear cache")
                        onClicked: { session.clearCache(); storagePage.refresh() }
                    }
                }
            }

            // -- About. G85 ---------------------------------------------------
            SettingsPage {
                id: aboutPage
                property string licence: ""
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    RowLayout {
                        spacing: Theme.s3
                        Image {
                            source: "qrc:/icons/window-256.png"
                            sourceSize: Qt.size(64, 64)
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 64
                        }
                        ColumnLayout {
                            spacing: 0
                            Text { text: "Aloha Social"; color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }
                            Text { textFormat: Text.PlainText; text: qsTr("Version %1").arg(aboutApp.version); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                            Text { textFormat: Text.PlainText; text: qsTr("Qt %1 · %2").arg(aboutApp.qtVersion).arg(aboutApp.platform)
                                   color: Theme.tertiaryLabel; font.pointSize: Theme.caption }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        Button { text: qsTr("Source code"); onClicked: Qt.openUrlExternally(aboutApp.sourceUrl) }
                        Button { text: qsTr("Privacy policy"); onClicked: Qt.openUrlExternally(aboutApp.privacyUrl) }
                        Button { text: qsTr("Report an Issue"); onClicked: Qt.openUrlExternally(aboutApp.issueUrl) }
                        Button { text: qsTr("About This Server…"); enabled: session.connected
                                 onClicked: aboutServerWindow.open() }
                        Button { text: qsTr("Keyboard Shortcuts"); onClicked: appMenu.trigger("help.shortcuts") }
                    }

                    // 11 §7 — only in the copies that look for updates themselves.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        visible: updates.offered
                        SettingsSeparator {}
                        SettingsLabel { text: qsTr("New versions") }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: updates.available.length > 0
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("Version %1 is available.").arg(updates.available)
                                textFormat: Text.PlainText
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                wrapMode: Text.Wrap
                            }
                            Button {
                                text: qsTr("Open Download Page")
                                flat: true
                                onClicked: updates.openReleasePage()
                            }
                        }
                        SettingsCheckBox {
                            Layout.fillWidth: true
                            text: qsTr("Look for new versions once a day")
                            checked: updates.enabled
                            onToggled: updates.enabled = checked
                        }
                        SettingsHint {
                            text: qsTr("Asks github.com, where Aloha Social is published. It sends the version you "
                                       + "have and nothing about you. You decide whether to download anything.")
                        }
                    }

                    SettingsSeparator {}
                    SettingsLabel { text: qsTr("Licences") }
                    SettingsHint {
                        text: qsTr("Aloha Social is free software under the GNU GPL, version 3 or later. It uses the "
                                   + "libraries below, each under its own licence. They are separate files, which you can "
                                   + "replace with your own builds.")
                    }
                    Repeater {
                        model: aboutApp.components
                        delegate: RowLayout {
                            id: component
                            required property var modelData
                            Layout.fillWidth: true
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: component.modelData.name
                                      + (component.modelData.version ? "  " + component.modelData.version : "")
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: component.modelData.licence
                                color: Theme.accent
                                font.pointSize: Theme.footnote
                                font.underline: licenceHover.hovered
                                Accessible.role: Accessible.Link
                                Accessible.name: qsTr("Show the %1 licence").arg(component.modelData.licence)
                                HoverHandler { id: licenceHover; cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: aboutPage.licence = aboutApp.licenceText(component.modelData.file) }
                                KeyboardPress { onPressed: aboutPage.licence = aboutApp.licenceText(component.modelData.file) }
                            }
                        }
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 260
                        visible: aboutPage.licence.length > 0
                        TextArea {
                            readOnly: true
                            wrapMode: TextEdit.Wrap
                            text: aboutPage.licence
                            font.family: "monospace"
                            font.pointSize: Theme.caption
                            Accessible.name: qsTr("Licence text")
                        }
                    }
                }
            }
        }
    }

    ConfirmDialog { id: confirm }

    // 03 §4 — the web app's words for signing out, asked here so the
    // question is in the window the person is looking at.
    Dialog {
        id: removeConfirm
        property string accountId: ""
        property string handle: ""
        anchors.centerIn: parent
        width: Math.min(400, root.width - Theme.s6)
        modal: true
        title: qsTr("Sign out of %1?").arg(Theme.plain(removeConfirm.handle))
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Sign out")
        onAccepted: root.app.removeAccount(removeConfirm.accountId)
        Text {
            width: removeConfirm.availableWidth
            text: qsTr("This removes the account from this computer. Your posts stay "
                       + "on the server.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // G78 — one filter: its name, where it applies, what it does, its words.
    Dialog {
        id: filterEditor
        property string filterId: ""
        property var words: []
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 480)
        modal: true
        title: filterEditor.filterId.length > 0 ? qsTr("Edit filter") : qsTr("New filter")
        standardButtons: Dialog.Cancel | Dialog.Save
        function openFor(f) {
            filterEditor.filterId = f ? f.id : ""
            filterTitle.text = f ? f.title : ""
            filterHide.checked = f ? f.action === "hide" : false
            const contexts = f ? f.contexts : ["home", "public", "thread"]
            for (let i = 0; i < contextChecks.count; ++i) {
                const box = contextChecks.itemAt(i)
                box.checked = contexts.indexOf(box.code) >= 0
            }
            filterEditor.words = f ? f.keywords.map((k) => ({ id: k.id, keyword: k.keyword,
                                                              wholeWord: k.wholeWord })) : []
            filterEditor.open()
        }
        onAccepted: {
            const contexts = []
            for (let i = 0; i < contextChecks.count; ++i) {
                if (contextChecks.itemAt(i).checked) contexts.push(contextChecks.itemAt(i).code)
            }
            session.filters.save({ id: filterEditor.filterId, title: filterTitle.text,
                                   action: filterHide.checked ? "hide" : "warn", contexts: contexts,
                                   keywords: filterEditor.words, expiresIn: 0 })
        }
        ColumnLayout {
            width: filterEditor.availableWidth
            spacing: Theme.s2
            TextField { id: filterTitle; Layout.fillWidth: true; Accessible.name: placeholderText; placeholderText: qsTr("Name") }
            Text { text: qsTr("Applies in"); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.s2
                Repeater {
                    id: contextChecks
                    model: [{ code: "home", label: qsTr("My Feed and lists") },
                            { code: "notifications", label: qsTr("Activities") },
                            { code: "public", label: qsTr("Local and Global") },
                            { code: "thread", label: qsTr("Conversations") },
                            { code: "account", label: qsTr("Profiles") }]
                    delegate: CheckBox {
                        required property var modelData
                        readonly property string code: modelData.code
                        text: modelData.label
                    }
                }
            }
            CheckBox { id: filterHide; text: qsTr("Hide completely instead of folding") }
            Text { text: qsTr("Words and phrases"); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
            Repeater {
                model: filterEditor.words
                delegate: RowLayout {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.keyword
                           + (modelData.wholeWord ? "  " + qsTr("(whole word)") : "")
                           color: Theme.label; font.pointSize: Theme.footnote }
                    ToolButton {
                        text: "✕"
                        contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.label }
                        Accessible.name: qsTr("Remove %1").arg(modelData.keyword)
                        onClicked: { const w = filterEditor.words.slice(); w.splice(index, 1)
                                     filterEditor.words = w }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TextField { id: newWord; Layout.fillWidth: true; Accessible.name: placeholderText; placeholderText: qsTr("Add a word or phrase")
                            onAccepted: addWord.clicked() }
                CheckBox { id: newWhole; text: qsTr("Whole word") }
                Button {
                    id: addWord
                    text: qsTr("Add")
                    enabled: newWord.text.trim().length > 0
                    onClicked: { filterEditor.words = filterEditor.words.concat(
                                     [{ id: "", keyword: newWord.text.trim(), wholeWord: newWhole.checked }])
                                 newWord.clear() }
                }
            }
        }
    }
}
