// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G89 — Nextcloud Social's Bluesky bridge: your account there (on or off,
// its handle, whether your blocks are published), following who a Bluesky
// account follows, Bluesky feeds, and what is moving on Bluesky.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Bluesky")
    width: 600
    height: 760
    minimumWidth: 420
    minimumHeight: 400
    color: Theme.background

    property var identity: null
    property bool off: false
    property bool busy: false
    property var feeds: []
    property var suggestedFeeds: []
    property var trends: []
    property var people: []
    signal openFeed(string path, string title)
    signal openProfile(string id)

    function open() { root.show(); root.raise(); root.requestActivate(); load() }
    function list(d) { return d && typeof d.length === "number" && typeof d !== "string" ? Array.from(d) : [] }
    function call(method, path, body, done) {
        const c = session.api(method, path, body)
        c.finished.connect((ok, d, error) => done(ok, d, error))
    }
    function load() {
        root.busy = true
        call("GET", "api/v1/social/bluesky/identity", null, (ok, d) => {
            root.busy = false
            root.off = !ok
            root.identity = ok ? d : null
            if (!ok) return
            call("GET", "api/v1/social/bluesky/feeds", null, (ok2, f) => { if (ok2) root.feeds = list(f.feeds) })
            call("GET", "api/v1/social/bluesky/feeds/suggested", null, (ok2, f) => { if (ok2) root.suggestedFeeds = list(f.feeds) })
            call("GET", "api/v1/social/bluesky/trends", null, (ok2, t) => { if (ok2) root.trends = list(t.trends) })
            call("GET", "api/v1/social/bluesky/suggestions", null, (ok2, a) => { if (ok2) root.people = list(a.accounts) })
        })
    }
    function feedPath(uri) { return "api/v1/timelines/bluesky?feed=" + encodeURIComponent(uri) }

    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    component Heading: Text {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s3
        color: Theme.label
        font.pointSize: Theme.headline
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    component Hint: Text {
        Layout.fillWidth: true
        color: Theme.secondaryLabel
        font.pointSize: Theme.caption
        wrapMode: Text.Wrap
    }
    component FeedRow: RowLayout {
        id: feedRow
        property var feed
        property bool saved: false
        Layout.fillWidth: true
        spacing: Theme.s2
        Rectangle {
            Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: 8; color: Theme.accentMuted; clip: true
            RemoteImage { anchors.fill: parent; visible: (feedRow.feed.avatar || "").length > 0; source: feedRow.feed.avatar || "" }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Text { Layout.fillWidth: true; text: feedRow.feed.name; color: Theme.label; font.pointSize: Theme.body; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; visible: text.length > 0; text: feedRow.feed.description || ""
                   color: Theme.secondaryLabel; font.pointSize: Theme.caption; elide: Text.ElideRight }
        }
        Button { text: qsTr("Open"); flat: true; onClicked: root.openFeed(root.feedPath(feedRow.feed.uri), feedRow.feed.name) }
        Button {
            text: feedRow.saved ? qsTr("Remove") : qsTr("Add")
            onClicked: feedRow.saved
                ? root.call("DELETE", "api/v1/social/bluesky/feeds?uri=" + encodeURIComponent(feedRow.feed.uri), null, () => root.load())
                : root.call("POST", "api/v1/social/bluesky/feeds", { feed: feedRow.feed.uri }, () => root.load())
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width - Theme.s5 * 2
            x: Theme.s5
            y: Theme.s4
            spacing: Theme.s2

            BusyIndicator { visible: root.busy; running: visible; Layout.alignment: Qt.AlignHCenter }
            Text {
                Layout.fillWidth: true
                visible: root.off && !root.busy
                text: qsTr("Bluesky is not switched on for this server.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.body
                wrapMode: Text.Wrap
            }

            // -- Your account on Bluesky ------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.identity !== null
                spacing: Theme.s2
                Heading { text: qsTr("Your Bluesky account") }
                Text {
                    Layout.fillWidth: true
                    text: root.identity ? "@" + root.identity.handle : ""
                    color: Theme.accent
                    font.pointSize: Theme.body
                    font.underline: handleHover.hovered
                    HoverHandler { id: handleHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: session.openContentLink(root.identity.url) }
                }
                CheckBox {
                    text: qsTr("Be on Bluesky")
                    checked: root.identity ? root.identity.active : false
                    onToggled: root.call("POST", "api/v1/social/bluesky/state", { active: checked },
                                         (ok, d, error) => { if (ok) root.identity = d; else session.toast(error) })
                }
                Hint { text: qsTr("Off, your account there is switched off and every Bluesky app is signed out of it. "
                                  + "Your handle stays yours.") }
                CheckBox {
                    text: qsTr("Publish my blocks")
                    checked: root.identity ? !!root.identity.publish_blocks : false
                    onToggled: root.call("POST", "api/v1/social/bluesky/publish-blocks", { publish: checked },
                                         (ok, d, error) => { if (!ok) session.toast(error) })
                }
                Hint { text: qsTr("On Bluesky a block is public. On, the Bluesky accounts you block are blocked there too.") }

                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: handleField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Your own domain, e.g. you.example.com")
                        text: root.identity && root.identity.custom_handle ? root.identity.custom_handle : ""
                    }
                    Button {
                        text: qsTr("Use as handle")
                        enabled: handleField.text.trim().length > 0
                        onClicked: root.call("POST", "api/v1/social/bluesky/handle", { handle: handleField.text.trim() },
                                             (ok, d, error) => { if (ok) root.load(); else session.toast(error) })
                    }
                    Button {
                        visible: root.identity && !!root.identity.custom_handle
                        text: qsTr("Back to %1").arg(root.identity ? root.identity.assigned_handle || "" : "")
                        flat: true
                        onClicked: root.call("DELETE", "api/v1/social/bluesky/handle", null, () => root.load())
                    }
                }
                Hint {
                    visible: root.identity && root.identity.custom_handle_broken === true
                    text: qsTr("Your domain no longer points to this account. Check its DNS record.")
                    color: Theme.destructive
                }

                Heading { text: qsTr("Follow who a Bluesky account follows") }
                RowLayout {
                    Layout.fillWidth: true
                    TextField { id: followFrom; Layout.fillWidth: true; placeholderText: qsTr("someone.bsky.social") }
                    Button {
                        text: qsTr("Follow them")
                        enabled: followFrom.text.trim().length > 0
                        onClicked: root.call("POST", "api/v1/social/bluesky/follow-from", { account: followFrom.text.trim() },
                            (ok, d, error) => session.toast(ok ? qsTr("Following them is under way. It can take a while.") : error))
                    }
                }

                Heading { text: qsTr("Your Bluesky feeds"); visible: root.feeds.length > 0 }
                Repeater { model: root.feeds; delegate: FeedRow { required property var modelData; feed: modelData; saved: true } }
                Heading { text: qsTr("Suggested feeds"); visible: root.suggestedFeeds.length > 0 }
                Repeater { model: root.suggestedFeeds; delegate: FeedRow { required property var modelData; feed: modelData } }

                Heading { text: qsTr("Trending on Bluesky"); visible: root.trends.length > 0 }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Repeater {
                        model: root.trends
                        delegate: Button {
                            required property var modelData
                            text: modelData.label || modelData.topic
                            flat: true
                            enabled: (modelData.feed || "").length > 0
                            onClicked: root.openFeed(root.feedPath(modelData.feed), modelData.label || modelData.topic)
                        }
                    }
                }
                Heading { text: qsTr("Suggested on Bluesky"); visible: root.people.length > 0 }
                Repeater {
                    model: root.people.slice(0, 20)
                    delegate: RowLayout {
                        id: person
                        required property var modelData
                        Layout.fillWidth: true
                        Rectangle {
                            Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: 16; color: Theme.accentMuted; clip: true
                            RemoteImage { anchors.fill: parent; source: person.modelData.avatar || "" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text { text: person.modelData.display_name || person.modelData.username; color: Theme.label
                                   font.pointSize: Theme.body; elide: Text.ElideRight; Layout.fillWidth: true }
                            Text { text: "@" + person.modelData.acct; color: Theme.secondaryLabel
                                   font.pointSize: Theme.caption; elide: Text.ElideRight; Layout.fillWidth: true }
                        }
                        Button { text: qsTr("Profile"); flat: true; onClicked: root.openProfile(person.modelData.id) }
                    }
                }
            }
            Item { implicitHeight: Theme.s5 }
        }
    }
}
