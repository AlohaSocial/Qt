// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §10 — Settings, and the two places this app has to be honest in public:
// the Sync section, which says plainly that Nextcloud Social has no live
// updates and no push, and the Privacy section, which shows 10 §5's statement
// verbatim rather than paraphrasing it.
Window {
    id: root

    width: 560
    height: 640
    minimumWidth: 460
    minimumHeight: 420
    title: qsTr("Settings")
    color: Theme.background

    /// The settings, held once as a typed member of the window.
    readonly property var prefs: settings

    function open() { root.show(); root.raise(); root.requestActivate() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs
            Layout.fillWidth: true
            TabButton { text: qsTr("Appearance") }
            TabButton { text: qsTr("Reading") }
            TabButton { text: qsTr("Feeds") }
            TabButton { text: qsTr("Sync") }
            TabButton { text: qsTr("Server") }
            TabButton { text: qsTr("Privacy") }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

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
                        onActivated: root.prefs.colourScheme =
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

                    // "Show desktop notifications" returns with the feature
                    // itself (G65): nothing posts a system notification yet,
                    // and a switch that changes nothing is not shown.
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
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.s2
                            Text {
                                text: modelData.present ? "✓" : "—"
                                color: modelData.present ? Theme.boost
                                                         : Theme.tertiaryLabel
                                font.pointSize: Theme.footnote
                                Layout.preferredWidth: 16
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    color: modelData.present ? Theme.label
                                                             : Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: modelData.note.length > 0
                                    text: modelData.note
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
}
