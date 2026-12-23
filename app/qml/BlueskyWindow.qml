// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G89 — Nextcloud Social's Bluesky bridge: your account there (on or off,
// its handle, whether your blocks are published), following who a Bluesky
// account follows, Bluesky feeds, and what is moving on Bluesky.
ServerPageWindow {
    id: root
    title: qsTr("Bluesky")
    height: 760
    nextcloudOnly: true
    nextcloudReason: qsTr("Your account on Bluesky belongs to your Nextcloud. Connect it to see and change it here.")

    property var identity: null
    property var feeds: []
    property var suggestedFeeds: []
    property var trends: []
    property var people: []
    /// The page is there but there is nothing to show on it: the server's
    /// own words for why.
    property string nothingHere: ""
    signal openProfile(string id)

    onLoadRequested: {
        const pages = session.pages
        root.nothingHere = ""
        root.ask(pages.blueskyIdentity(), (d) => {
            root.identity = d
            root.loadFeeds()
            root.ask(pages.blueskySuggestedFeeds(), (list) => root.suggestedFeeds = list, () => {})
            root.ask(pages.blueskyTrends(), (list) => root.trends = list, () => {})
            root.ask(pages.blueskySuggestions(), (list) => root.people = list, () => {})
        }, (error, call) => {
            root.identity = null
            // Only a 404 says there is no Bluesky here; anything else is a
            // failure and is said as one.
            if (call.status === 404) root.nothingHere = error
            else root.error = error
        })
    }
    function loadFeeds() { root.ask(session.pages.blueskyFeeds(), (list) => root.feeds = list) }
    function openFeed(uri, title) { session.raiseRequested(); session.pages.openBlueskyFeed(uri, title) }
    function openOwnProfile() { if (root.identity && root.identity.url) session.openContentLink(root.identity.url) }

    component Hint: Text {
        textFormat: Text.PlainText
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
            Text { Layout.fillWidth: true; text: feedRow.feed.name; textFormat: Text.PlainText; color: Theme.label; font.pointSize: Theme.body; elide: Text.ElideRight }
            Text { Layout.fillWidth: true; visible: text.length > 0; text: feedRow.feed.description || ""; textFormat: Text.PlainText
                   color: Theme.secondaryLabel; font.pointSize: Theme.caption; elide: Text.ElideRight }
        }
        Button { text: qsTr("Open"); flat: true; onClicked: root.openFeed(feedRow.feed.uri, feedRow.feed.name) }
        Button {
            text: feedRow.saved ? qsTr("Remove") : qsTr("Add")
            flat: true
            onClicked: root.ask(feedRow.saved ? session.pages.removeBlueskyFeed(feedRow.feed.uri)
                                              : session.pages.saveBlueskyFeed(feedRow.feed.uri),
                                () => root.loadFeeds())
        }
    }

    Text {
        Layout.fillWidth: true
        visible: root.nothingHere.length > 0
        text: root.nothingHere
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        font.pointSize: Theme.body
        wrapMode: Text.Wrap
    }

    // -- Your account on Bluesky ------------------------------------
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.identity !== null
        spacing: Theme.s2
        PageHeading { text: qsTr("Your Bluesky account") }
        Text {
            Layout.fillWidth: true
            text: root.identity ? "@" + root.identity.handle : ""
            textFormat: Text.PlainText
            color: Theme.accent
            Accessible.role: Accessible.Link
            Accessible.name: qsTr("See your profile on Bluesky")
            font.pointSize: Theme.body
            font.underline: handleHover.hovered
            HoverHandler { id: handleHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.openOwnProfile() }
            KeyboardPress { onPressed: root.openOwnProfile() }
        }
        ServerSwitch {
            id: presence
            text: qsTr("Be on Bluesky")
            hint: qsTr("Off, your account there is switched off and every Bluesky app is signed out of it. "
                       + "Your handle stays yours.")
            value: root.identity !== null && root.identity.active === true
            onTurned: (on) => presence.put(session.pages.setBlueskyActive(on))
            onSaved: (d) => root.identity = d
        }
        ServerSwitch {
            id: publishBlocks
            text: qsTr("Publish my blocks")
            hint: qsTr("On Bluesky a block is public. On, the Bluesky accounts you block are blocked there too.")
            value: root.identity !== null && root.identity.publish_blocks === true
            onTurned: (on) => publishBlocks.put(session.pages.setBlueskyPublishBlocks(on))
            // Only this field comes back.
            onSaved: (d) => root.identity = Object.assign({}, root.identity, { publish_blocks: d.publish_blocks })
        }

        PageHeading { text: qsTr("A handle on your own domain") }
        Hint {
            visible: root.identity !== null && root.identity.custom_handle_broken === true
            text: qsTr("Your domain no longer points to this account. Check its DNS record.")
            color: Theme.destructive
        }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: handleField
                Layout.fillWidth: true
                placeholderText: qsTr("Your own domain, e.g. you.example.com")
                text: root.identity && root.identity.custom_handle ? root.identity.custom_handle : ""
                Accessible.name: qsTr("Your own domain")
                onAccepted: if (useHandle.enabled) useHandle.clicked()
            }
            Button {
                id: useHandle
                text: qsTr("Use as handle…")
                enabled: handleField.text.trim().length > 0
                onClicked: handlePassword.ask(qsTr("Use %1 as your handle").arg(handleField.text.trim()))
            }
            Button {
                visible: root.identity !== null && !!root.identity.custom_handle
                text: qsTr("Back to %1").arg(Theme.plain(root.identity ? root.identity.assigned_handle || "" : ""))
                flat: true
                onClicked: root.ask(session.pages.removeBlueskyHandle(), () => root.reload())
            }
        }
        Hint {
            text: qsTr("Your domain must name your Bluesky account first: %1.").arg(root.identity ? root.identity.did : "")
            textFormat: Text.PlainText
        }

        PageHeading { text: qsTr("Follow who a Bluesky account follows") }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: followFrom
                Layout.fillWidth: true
                placeholderText: qsTr("someone.bsky.social")
                Accessible.name: qsTr("A Bluesky account")
                onAccepted: if (followThem.enabled) followThem.clicked()
            }
            Button {
                id: followThem
                text: qsTr("Follow them")
                enabled: followFrom.text.trim().length > 0 && root.pending === 0
                onClicked: root.ask(session.pages.blueskyFollowFrom(followFrom.text), () => {
                    followFrom.clear()
                    session.toast(qsTr("Following them is under way. It can take a while."))
                })
            }
        }
        Hint { text: qsTr("Your old Bluesky account, for instance. Everybody it follows is followed from here, a few at a time.") }

        PageHeading { text: qsTr("Your Bluesky feeds"); visible: root.feeds.length > 0 }
        Repeater { model: root.feeds; delegate: FeedRow { required property var modelData; feed: modelData; saved: true } }
        PageHeading { text: qsTr("Suggested feeds"); visible: root.suggestedFeeds.length > 0 }
        Repeater { model: root.suggestedFeeds; delegate: FeedRow { required property var modelData; feed: modelData } }

        PageHeading { text: qsTr("Trending on Bluesky"); visible: root.trends.length > 0 }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s2
            Repeater {
                model: root.trends
                delegate: Button {
                    required property var modelData
                    text: Theme.plain(modelData.label || modelData.topic)
                    flat: true
                    enabled: (modelData.feed || "").length > 0
                    onClicked: root.openFeed(modelData.feed, modelData.label || modelData.topic)
                }
            }
        }
        PageHeading { text: qsTr("Suggested on Bluesky"); visible: root.people.length > 0 }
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
                           textFormat: Text.PlainText
                           font.pointSize: Theme.body; elide: Text.ElideRight; Layout.fillWidth: true }
                    Text { textFormat: Text.PlainText; text: "@" + person.modelData.acct; color: Theme.secondaryLabel
                           font.pointSize: Theme.caption; elide: Text.ElideRight; Layout.fillWidth: true }
                }
                Button { text: qsTr("Profile"); flat: true; onClicked: root.openProfile(person.modelData.id) }
            }
        }
    }

    // The server wants to be sure it is the person: an app password is not
    // enough for this one.
    PasswordDialog {
        id: handlePassword
        onConfirmed: (password) => {
            const handle = handleField.text
            root.ask(session.pages.setBlueskyHandle(handle, password), () => { handlePassword.close(); root.reload() },
                     (error) => handlePassword.refuse(error))
        }
    }
}
