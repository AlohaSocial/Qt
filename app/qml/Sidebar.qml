// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts

// 05 §1 — the search field at the top, as the web app has it; then the modes;
// then Direct messages and Discover; the account drawer at the bottom.
Rectangle {
    id: root
    // Transparent where the platform draws a material behind the window.
    color: Theme.sidebarFill

    property int currentMode: 0
    readonly property var app: session
    readonly property bool hasAccount: root.app.signedIn || root.app.sessionExpired
    signal searchRequested()
    signal settingsRequested()

    // 06 §9 rule 3 — a mode with no server support is hidden, not broken.
    // News is gated on the server's only_news filter, so it is absent until
    // capability detection finds it.
    //
    // 05 §1 — the six content modes first, then the three that are about you
    // rather than about a feed. `signedIn` marks the ones that cannot work
    // for a reader who has not signed in; they are dimmed rather than hidden,
    // because their absence would look like a missing feature.
    property var modes: [
        { name: qsTr("My Feed"),       glyph: "⌂", badge: false, signedIn: false },
        { name: qsTr("Activities"),    glyph: "⚑", badge: true,  signedIn: true  },
        { name: qsTr("Photos"),        glyph: "▣", badge: false, signedIn: false },
        { name: qsTr("Videos"),        glyph: "▶", badge: false, signedIn: false },
        { name: qsTr("Shorts"),        glyph: "↓", badge: false, signedIn: false },
        { name: qsTr("Audio"),         glyph: "♪", badge: false, signedIn: false },
        { name: qsTr("Search"),        glyph: "⌕", badge: false, signedIn: false },
        { name: qsTr("Direct messages"), glyph: "✉", badge: false, signedIn: true  },
        { name: qsTr("Lists"),         glyph: "☰", badge: false, signedIn: true  }
    ]
    // Indices into `modes`, named so the shell does not carry magic numbers.
    readonly property int homeMode: 0
    readonly property int notificationsMode: 1
    readonly property int searchMode: 6
    readonly property int messagesMode: 7
    readonly property int listsMode: 8

    // The scrim sits between the material and the sidebar's contents.
    Rectangle {
        anchors.fill: parent
        color: Theme.sidebarScrim
        visible: chrome.vibrantSidebar
    }

    Rectangle {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 1
        color: Theme.separator
        // A vibrant sidebar needs no hairline: the material already reads as
        // a separate plane.
        visible: !chrome.vibrantSidebar
    }

    ColumnLayout {
        anchors {
            fill: parent
            margins: Theme.s2
            // 05 §2 — clear the window's own close/minimise/zoom controls,
            // which float over the content once it runs under the title bar.
            topMargin: chrome.titleBarInset + Theme.s2
        }
        spacing: Theme.s3

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.s1
            Layout.rightMargin: Theme.s1
            implicitHeight: 24
            radius: 6
            color: Theme.dark ? Theme.translucent(Qt.rgba(1, 1, 1, 1), 0.08)
                              : Theme.translucent(Qt.rgba(0, 0, 0, 1), 0.05)

            // It used to be a picture of a search field. It goes to the
            // search pane now.
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Search")
            Accessible.onPressAction: root.searchRequested()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.searchRequested() }

            RowLayout {
                anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
                spacing: 4
                Text {
                    text: "\u2315"
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Search")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    elide: Text.ElideRight
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: root.modes
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s1
                    Layout.rightMargin: Theme.s1
                    implicitHeight: 28
                    // A rounded translucent fill, as AppKit draws a source
                    // list selection — 05 §2.
                    radius: 6
                    color: index === root.currentMode ? Theme.sidebarSelected
                         : itemHover.hovered ? Theme.sidebarHover : "transparent"
                    opacity: modelData.signedIn && !session.signedIn ? 0.45 : 1.0
                    HoverHandler { id: itemHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: if (!modelData.signedIn || session.signedIn) {
                            root.currentMode = index
                        }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Accessible.description: modelData.signedIn && !session.signedIn
                                            ? qsTr("Sign in to use this") : ""

                    RowLayout {
                        anchors { fill: parent; leftMargin: Theme.s2
                                  rightMargin: Theme.s2 }
                        spacing: Theme.s2
                        Text {
                            text: modelData.glyph
                            color: index === root.currentMode ? Theme.accent
                                                              : Theme.secondaryLabel
                            font.pointSize: Theme.caption
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.name
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            // AppKit marks a source-list selection with the
                            // fill, not with weight.
                            font.weight: index === root.currentMode
                                         ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                        // 05 §7 — the unread count, capped at 99 by the
                        // server, sits on the row it belongs to.
                        Rectangle {
                            visible: (modelData.badge === true) && notificationModel.unread > 0
                            implicitWidth: Math.max(16, badgeText.implicitWidth + 8)
                            implicitHeight: 16
                            radius: 8
                            color: Theme.accent
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: notificationModel.unread
                                color: Theme.dark ? "#241d19" : "#ffffff"
                                font.pointSize: Theme.caption
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        // 05 §10 — the saved timelines. Not modes: they open over whatever
        // is showing and close back to it, because they are somewhere you
        // visit rather than somewhere you live.
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            visible: session.signedIn

            Text {
                Layout.leftMargin: Theme.s2
                Layout.topMargin: Theme.s2
                text: qsTr("Saved")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                font.bold: true
            }
            SidebarLink {
                Layout.fillWidth: true
                glyph: "⚑"
                label: qsTr("Bookmarks")
                onActivated: session.saved.showBookmarks()
            }
            SidebarLink {
                Layout.fillWidth: true
                glyph: "★"
                label: qsTr("Favourites")
                onActivated: session.saved.showFavourites()
            }
        }

        Item { Layout.fillHeight: true }

        SidebarLink {
            Layout.fillWidth: true
            glyph: "⚙"
            label: qsTr("Settings")
            onActivated: root.settingsRequested()
        }

        // The account drawer: Activities sits here rather than in the sidebar
        // above, because the sidebar is feeds and this is about you — 05 §1.
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            // This was a hardcoded name and handle. It is the signed-in
            // account now, and says so honestly when there is not one.
            Avatar {
                initials: root.hasAccount
                          ? root.app.displayName.substring(0, 1).toUpperCase() : "?"
                hue: 24
                size: 28
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    text: root.hasAccount ? root.app.displayName
                                          : qsTr("Not signed in")
                    color: Theme.label
                    font.pointSize: Theme.caption
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    // 03 §5 — an expired account is still this account.
                    text: root.app.signedIn ? root.app.handle
                        : root.app.sessionExpired ? qsTr("Needs a new sign-in")
                        : root.app.connected ? qsTr("Reading as a guest")
                                            : qsTr("No server")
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
                    text: root.app.syncText
                    color: root.app.live ? Theme.boost : Theme.tertiaryLabel
                    font.pointSize: Theme.caption * 0.9
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }
}
