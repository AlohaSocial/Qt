// SPDX-License-Identifier: MIT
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs
            Layout.fillWidth: true
            TabButton { text: qsTr("Accounts") }
            TabButton { text: qsTr("Appearance") }
            TabButton { text: qsTr("Reading") }
            TabButton { text: qsTr("Posting") }
            TabButton { text: qsTr("Feeds") }
            TabButton { text: qsTr("Sync") }
            TabButton { text: qsTr("Notifications") }
            TabButton { text: qsTr("Desktop") }
            TabButton { text: qsTr("Server") }
            TabButton { text: qsTr("Privacy") }
        }

        StackLayout {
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
                                        text: accountRow.displayName
                                        color: Theme.label
                                        font.pointSize: Theme.footnote
                                        font.bold: accountRow.active
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        Layout.fillWidth: true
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
                        Layout.fillWidth: true
                        model: [qsTr("Follow the system"), qsTr("Light"),
                                qsTr("Dark")]
                        currentIndex: root.prefs.colourScheme === "light" ? 1
                                    : root.prefs.colourScheme === "dark" ? 2 : 0
                        onActivated: (index) => root.prefs.colourScheme =
                            index === 1 ? "light" : index === 2 ? "dark" : "system"
                    }

                    SettingsSeparator {}

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Reduce motion")
                        checked: root.prefs.reduceMotion
                        onToggled: root.prefs.reduceMotion = checked
                    }
                    SettingsHint {
                        text: qsTr("Removes transitions and stops Shorts "
                                   + "advancing on their own.")
                    }
                }
            }

            // -- Reading ----------------------------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Always expand content warnings")
                        checked: root.prefs.alwaysExpandContentWarnings
                        onToggled: root.prefs.alwaysExpandContentWarnings = checked
                    }
                    CheckBox {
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

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Play videos automatically")
                        checked: root.prefs.autoplayVideo
                        onToggled: root.prefs.autoplayVideo = checked
                    }
                    CheckBox {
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
                        CheckBox {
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
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Mark media as sensitive by default")
                        checked: root.prefs.defaultSensitive
                        onToggled: root.prefs.defaultSensitive = checked
                    }
                    SettingsSeparator {}
                    CheckBox {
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
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Ask before posting")
                        checked: root.prefs.askBeforePosting
                        onToggled: root.prefs.askBeforePosting = checked
                    }
                    SettingsSeparator {}
                    CheckBox {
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
                        delegate: CheckBox {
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

                    SettingsSeparator {}

                    SettingsLabel { text: qsTr("My Feed") }
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show boosts")
                        checked: root.prefs.showBoosts
                        onToggled: root.prefs.showBoosts = checked
                    }
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show replies")
                        checked: root.prefs.showReplies
                        onToggled: root.prefs.showReplies = checked
                    }
                    SettingsHint {
                        text: qsTr("Replies in a thread by its author, and replies to "
                                   + "you, always show.")
                    }
                    CheckBox {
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
                            text: root.prefs.syncSummary
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                    }

                    SettingsLabel { text: qsTr("Check for new posts every") }
                    ComboBox {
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

                    CheckBox {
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
                        delegate: CheckBox {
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

                    CheckBox {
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
                        CheckBox {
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
                        CheckBox {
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

                    CheckBox {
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
                        text: root.prefs.serverSoftware
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    SettingsLabel { text: qsTr("API base") }
                    Text {
                        Layout.fillWidth: true
                        text: root.prefs.apiBase
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.WrapAnywhere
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
                                    text: capability.modelData.name
                                    color: capability.modelData.present ? Theme.label
                                                             : Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: capability.modelData.note.length > 0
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

            // -- Privacy. 10 §5, verbatim. ----------------------------------
            SettingsPage {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s3

                    SettingsLabel { text: qsTr("AI and your words") }
                    Text {
                        Layout.fillWidth: true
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
                        text: session.credentialStore
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    // 03 §4 — the web app's words for signing out, asked here so the
    // question is in the window the person is looking at.
    Dialog {
        id: removeConfirm
        property string accountId: ""
        property string handle: ""
        anchors.centerIn: parent
        width: Math.min(400, root.width - Theme.s6)
        modal: true
        title: qsTr("Sign out of %1?").arg(removeConfirm.handle)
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
}
