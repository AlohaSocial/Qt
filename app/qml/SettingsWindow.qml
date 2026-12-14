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

    function open() { root.show(); root.raise(); root.requestActivate() }

    // A break-reminder length changed on another device shows up here.
    onVisibleChanged: if (visible) session.breakReminderPreference.refresh()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs
            Layout.fillWidth: true
            TabButton { text: qsTr("Appearance") }
            TabButton { text: qsTr("Reading") }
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
                            value: settings.textScale
                            onMoved: settings.textScale = value
                            Accessible.name: qsTr("Text size")
                        }
                        Text {
                            text: Math.round(settings.textScale * 100) + "%"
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
                        currentIndex: settings.colourScheme === "light" ? 1
                                    : settings.colourScheme === "dark" ? 2 : 0
                        onActivated: settings.colourScheme =
                            index === 1 ? "light" : index === 2 ? "dark" : "system"
                    }

                    SettingsSeparator {}

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Reduce motion")
                        checked: settings.reduceMotion
                        onToggled: settings.reduceMotion = checked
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
                        checked: settings.alwaysExpandContentWarnings
                        onToggled: settings.alwaysExpandContentWarnings = checked
                    }
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Always show sensitive media")
                        checked: settings.alwaysShowSensitiveMedia
                        onToggled: settings.alwaysShowSensitiveMedia = checked
                    }
                    SettingsHint {
                        text: qsTr("This is a reading preference only. It does "
                                   + "not change how your own posts are marked.")
                    }

                    SettingsSeparator {}

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Play videos automatically")
                        checked: settings.autoplayVideo
                        onToggled: settings.autoplayVideo = checked
                    }
                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Ask before boosting")
                        checked: settings.confirmBeforeBoosting
                        onToggled: settings.confirmBeforeBoosting = checked
                    }

                    SettingsSeparator {}

                    // 05 §10 / §12 — each person's own choice, kept on their
                    // server where it can be and on this device otherwise.
                    BreakReminderSetting {
                        Layout.fillWidth: true
                        preference: session.breakReminderPreference
                    }

                    SettingsSeparator {}

                    // 10 §3 — hidden entirely, not shown disabled: this is
                    // the administrator's decision and there is nothing the
                    // reader can do about it.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        visible: settings.translationAvailable

                        SettingsLabel { text: qsTr("Translation") }
                        CheckBox {
                            Layout.fillWidth: true
                            text: qsTr("Offer to translate posts")
                            checked: settings.translationEnabled
                            onToggled: settings.translationEnabled = checked
                        }
                        SettingsHint {
                            text: qsTr("Translation runs on your server, using "
                                       + "the provider your administrator "
                                       + "chose. See Privacy.")
                        }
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
                            text: settings.syncSummary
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
                            currentIndex = indexOfValue(settings.pollIntervalSeconds)
                        onActivated: settings.pollIntervalSeconds = currentValue
                    }
                    SettingsHint {
                        text: qsTr("A shorter interval uses more of your "
                                   + "server's rate limit. 90 seconds is what "
                                   + "the phone app uses.")
                    }

                    SettingsSeparator {}

                    CheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Show desktop notifications")
                        checked: settings.desktopNotifications
                        onToggled: settings.desktopNotifications = checked
                    }
                    SettingsHint {
                        text: qsTr("Only while Aloha is running. This server "
                                   + "has no push notifications, so nothing "
                                   + "arrives when the app is closed.")
                        visible: !settings.streamingAvailable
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
                        text: settings.serverSoftware
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    SettingsLabel { text: qsTr("API base") }
                    Text {
                        Layout.fillWidth: true
                        text: settings.apiBase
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
                        model: settings.capabilityRows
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
                        text: settings.privacyStatement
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
