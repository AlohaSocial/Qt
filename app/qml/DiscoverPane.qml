// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// G74 — Discover: people to follow (the server's suggestions and its
// profile directory), its starter packs, the photos and videos people look
// at and the hashtags being used, in the web app's order; then the posts and
// links being shared now.
Item {
    id: root
    readonly property var search: session.search

    readonly property bool pictures: session.pages.available && !desktop.focusMode
    signal openStatus(string statusId)
    signal openProfile(string accountId)
    signal openMedia(var attachments, int index, string author)

    Component.onCompleted: {
        root.search.loadDiscovery()
        root.search.loadDirectory("active", false)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // G91 — trends wait while Focus is on.
        Text {
            Layout.fillWidth: true
            Layout.margins: Theme.s3
            Layout.bottomMargin: 0
            visible: desktop.focusMode && tabs.currentIndex >= tabs.firstTrend
            text: qsTr("Trends are hidden while Focus is on.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        TabBar {
            id: tabs
            Layout.fillWidth: true
            Layout.margins: Theme.s3
            /// People and Starter packs are no trends.
            readonly property int firstTrend: 2
            /// What the names leave free, for each tab; without any, the bar
            /// scrolls and no name is cut short.
            readonly property real spare: {
                let names = 0, shown = 0
                for (const tab of tabs.contentChildren) {
                    if (tab.visible) { names += tab.implicitWidth; shown += 1 }
                }
                return Math.max(0, (tabs.availableWidth - names - tabs.spacing * (shown - 1)) / shown)
            }
            component Tab: TabButton { width: visible ? implicitWidth + tabs.spare : 0 }
            Tab { text: qsTr("People") }
            Tab { text: qsTr("Starter packs"); visible: session.pages.available }
            // What people are looking at: Nextcloud Social's own ranking.
            Tab { text: qsTr("Photos"); visible: root.pictures }
            Tab { text: qsTr("Videos"); visible: root.pictures }
            Tab { text: qsTr("Hashtags") }
            Tab { text: qsTr("Posts") }
            Tab { text: qsTr("Links") }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            // People: suggestions first, then the directory.
            ScrollView {
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: parent.width
                    spacing: 0
                    SearchSection {
                        Layout.fillWidth: true
                        visible: root.search.suggestions.count > 0
                        title: qsTr("Suggested for you")
                    }
                    Repeater {
                        model: root.search.suggestions
                        delegate: RowLayout {
                            id: suggestion
                            required property int index
                            required property var model
                            Layout.fillWidth: true
                            spacing: 0
                            AccountRow {
                                Layout.fillWidth: true
                                index: suggestion.index
                                accountId: suggestion.model.accountId
                                displayName: suggestion.model.displayName
                                handle: suggestion.model.handle
                                avatarUrl: suggestion.model.avatarUrl
                                avatarInitials: suggestion.model.avatarInitials
                                avatarHue: suggestion.model.avatarHue
                                notePlain: suggestion.model.notePlain
                                locked: suggestion.model.locked
                                bot: suggestion.model.bot
                                following: suggestion.model.following
                                followedBy: suggestion.model.followedBy
                                requested: suggestion.model.requested
                                blocking: suggestion.model.blocking
                                relationshipKnown: suggestion.model.relationshipKnown
                                onOpenRequested: (id) => root.openProfile(id)
                                onFollowToggled: (row) => root.search.suggestions.toggleFollow(row)
                            }
                            ToolButton {
                                text: "✕"
                                contentItem: Icon { name: "close"; fallback: "✕"; size: 14; color: Theme.tertiaryLabel }
                                Accessible.name: qsTr("Don't suggest again")
                                ToolTip.text: Accessible.name
                                ToolTip.visible: hovered
                                onClicked: root.search.dismissSuggestion(suggestion.index)
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        SearchSection { Layout.fillWidth: true; title: qsTr("Profile directory") }
                        ComboBox {
                            id: directoryOrder
                            Accessible.name: qsTr("Order")
                            model: [qsTr("Recently active"), qsTr("New here")]
                            onActivated: (i) => root.search.loadDirectory(i === 1 ? "new" : "active",
                                                                         localOnly.checked)
                        }
                        CheckBox {
                            id: localOnly
                            text: qsTr("This server only")
                            onToggled: root.search.loadDirectory(directoryOrder.currentIndex === 1
                                                                 ? "new" : "active", checked)
                        }
                    }
                    Repeater {
                        model: root.search.directory
                        delegate: AccountRow {
                            Layout.fillWidth: true
                            onOpenRequested: (id) => root.openProfile(id)
                            onFollowToggled: (row) => root.search.directory.toggleFollow(row)
                        }
                    }
                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.margins: Theme.s3
                        visible: root.search.directory.count > 0
                        text: qsTr("Show more")
                        onClicked: root.search.loadMoreDirectory()
                    }
                }
            }

            ScrollView {
                clip: true
                contentWidth: availableWidth
                StarterPacks {
                    width: parent.width
                    onOpened: (slug) => session.pages.open("starter-packs", { pack: slug })
                }
            }

            PopularMedia { kind: "image"; onOpenStatus: (id) => root.openStatus(id) }
            PopularMedia { kind: "video"; onOpenStatus: (id) => root.openStatus(id) }

            // Hashtags being used now.
            ListView {
                clip: true
                model: desktop.focusMode ? null : root.search.trendingTags
                delegate: TagRow {
                    required property string name
                    required property string usesText
                    width: ListView.view.width
                    tagName: name
                    detail: usesText
                    onActivated: session.openHashtag(name)
                }
                Text {
                    anchors.centerIn: parent
                    visible: parent.count === 0
                    text: qsTr("This server doesn't publish trends.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                }
            }

            // Posts being shared.
            ListView {
                id: posts
                // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.
                activeFocusOnTab: true
                currentIndex: -1
                Keys.onPressed: (event) => { if (ListKeys.handle(posts, event, session)) event.accepted = true }
                clip: true
                model: desktop.focusMode ? null : root.search.trendingStatuses
                reuseItems: true
                delegate: StatusRow {
                    onOpenRequested: (id) => root.openStatus(id)
                    onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
                }
                Text {
                    anchors.centerIn: parent
                    visible: parent.count === 0
                    text: qsTr("No popular posts right now.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                }
            }

            // Links being shared.
            ListView {
                clip: true
                model: desktop.focusMode ? null : root.search.trendingLinks
                delegate: LinkRow { width: ListView.view.width }
                Text {
                    anchors.centerIn: parent
                    visible: parent.count === 0
                    text: qsTr("No news is being shared right now.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                }
            }
        }
    }
}
