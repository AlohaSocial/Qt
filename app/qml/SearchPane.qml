// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §8 — one field, three kinds of result, and discovery behind an empty
// field. The three result kinds are sections of one scroller rather than
// tabs: a search for "qt" that finds a person, a tag and nine posts should
// show all three without making anyone hunt.
Item {
    id: root

    readonly property var search: session.search

    signal openStatus(string statusId)
    signal openProfile(string accountId)
    signal openMedia(var attachments, int index, string author)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // The field.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 52
            color: Theme.background
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
            RowLayout {
                anchors {
                    fill: parent
                    leftMargin: Theme.s4
                    rightMargin: Theme.s4
                }
                spacing: Theme.s2

                TextField {
                    id: field
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search people, hashtags and posts")
                    text: root.search.query
                    onTextEdited: root.search.query = text
                    // Return means now: the debounce exists for typing, not
                    // for a person who has finished.
                    onAccepted: root.search.searchNow()
                    Accessible.name: qsTr("Search")

                    background: Rectangle {
                        radius: 6
                        color: Theme.surfaceRaised
                        border.width: field.activeFocus ? 1 : 0
                        border.color: Theme.accent
                    }
                    color: Theme.label
                    font.pointSize: Theme.footnote
                }

                BusyIndicator {
                    running: root.search.searching
                    visible: running
                    implicitWidth: 18
                    implicitHeight: 18
                }

                ToolButton {
                    visible: root.search.query.length > 0
                    text: "✕"
                    contentItem: Icon { name: "close"; fallback: "✕"; size: 16; color: Theme.label }
                    onClicked: { root.search.query = ""; field.clear() }
                    Accessible.name: qsTr("Clear search")
                }
            }
        }

        // 05 §11 — the error state is designed, not a silent empty list.
        Rectangle {
            Layout.fillWidth: true
            visible: root.search.error.length > 0
            implicitHeight: errorText.implicitHeight + Theme.s3 * 2
            color: Theme.accentMuted
            Text {
                id: errorText
                anchors { fill: parent; margins: Theme.s3 }
                text: root.search.error
                color: Theme.label
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 0

                // -- Discovery, behind an empty field. 05 §8. ---------------
                SearchSection {
                    Layout.fillWidth: true
                    visible: root.search.showingDiscovery
                             && root.search.trendingTags.count > 0
                    title: qsTr("Trending now")
                }
                Repeater {
                    model: root.search.showingDiscovery ? root.search.trendingTags
                                                        : null
                    delegate: TagRow {
                        required property int index
                        required property string name
                        required property string usesText
                        Layout.fillWidth: true
                        tagName: name
                        detail: usesText
                        onActivated: root.search.trendingTags
                                     && session.openHashtag(name)
                    }
                }

                SearchSection {
                    Layout.fillWidth: true
                    visible: root.search.showingDiscovery
                             && root.search.suggestions.count > 0
                    title: qsTr("People you might follow")
                }
                Repeater {
                    model: root.search.showingDiscovery ? root.search.suggestions : null
                    delegate: AccountRow {
                        Layout.fillWidth: true
                        onOpenRequested: (id) => root.openProfile(id)
                        onFollowToggled: (row) => root.search.suggestions.toggleFollow(row)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s5
                    horizontalAlignment: Text.AlignHCenter
                    visible: root.search.showingDiscovery
                             && !root.search.discoveryAvailable
                    // 02 §3 — trends are not a required route, and a server
                    // without them is not broken.
                    text: qsTr("Type to search.\nThis server doesn't publish "
                               + "trends or suggestions.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }

                // -- Results ------------------------------------------------
                SearchSection {
                    Layout.fillWidth: true
                    visible: !root.search.showingDiscovery
                             && root.search.accounts.count > 0
                    title: qsTr("People")
                }
                Repeater {
                    model: root.search.showingDiscovery ? null : root.search.accounts
                    delegate: AccountRow {
                        Layout.fillWidth: true
                        onOpenRequested: (id) => root.openProfile(id)
                        onFollowToggled: (row) => root.search.accounts.toggleFollow(row)
                    }
                }

                SearchSection {
                    Layout.fillWidth: true
                    visible: !root.search.showingDiscovery && root.search.tags.count > 0
                    title: qsTr("Hashtags")
                }
                Repeater {
                    model: root.search.showingDiscovery ? null : root.search.tags
                    delegate: TagRow {
                        required property int index
                        required property string name
                        required property string usesText
                        Layout.fillWidth: true
                        tagName: name
                        detail: usesText
                        onActivated: session.openHashtag(name)
                    }
                }

                SearchSection {
                    Layout.fillWidth: true
                    visible: !root.search.showingDiscovery
                             && root.search.statuses.count > 0
                    title: qsTr("Posts")
                }
                Repeater {
                    model: root.search.showingDiscovery ? null : root.search.statuses
                    delegate: StatusRow {
                        Layout.fillWidth: true
                        onOpenRequested: (id) => root.openStatus(id)
                        onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s5
                    horizontalAlignment: Text.AlignHCenter
                    visible: !root.search.showingDiscovery && !root.search.searching
                             && !root.search.hasResults && root.search.error.length === 0
                    text: qsTr("Nothing found for “%1”.").arg(root.search.query)
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }

                Item { Layout.preferredHeight: Theme.s5 }
            }
        }
    }

    Component.onCompleted: root.search.loadDiscovery()
}
