// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// G60 — the profile's ⋯ menu, in the web app's words where it has them and
// Apple's otherwise: what you get from them (boosts, notifications), what
// you say about them (featuring, a private note), their address, and — last —
// muting, blocking (them or their server) and reporting. Built for one
// opening, like the post menu: what does not apply is taken out, not
// disabled. Mute, Block and Block <server> ask first.
Menu {
    id: root

    required property var app
    required property var profile
    required property var media

    signal noteRequested()
    signal removeFollowerRequested()
    signal blockServerRequested()
    signal messageRequested()

    readonly property bool other: !root.profile.isSelf && root.app.signedIn
    readonly property bool hasUrl: root.profile.profileUrl.length > 0

    Component.onCompleted: {
        const drop = []
        if (!root.other || !root.profile.following) {
            drop.push(boostsItem, notifyItem, featureItem, listItem, followSeparator)
        }
        if (!root.other) drop.push(messageItem, noteItem)
        if (!root.other || !root.profile.followedBy) drop.push(removeFollowerItem)
        if (!root.hasUrl) drop.push(copyItem, browserItem)
        if (!root.other) {
            drop.push(moderationSeparator, muteItem, blockItem, blockServerItem, reportItem)
        } else if (root.profile.remoteHost.length === 0 || root.profile.domainBlocking) {
            drop.push(blockServerItem)
        }
        if (!root.other || !root.hasUrl) drop.push(addressSeparator)
        for (const item of drop) {
            root.removeItem(item)
        }
    }

    MenuItem {
        id: boostsItem
        // Nextcloud Social enforces it in the timeline query, not by
        // filtering a page.
        text: root.profile.showingReblogs ? qsTr("Hide their boosts") : qsTr("Show their boosts")
        onTriggered: root.profile.toggleShowBoosts()
    }
    MenuItem {
        id: notifyItem
        text: root.profile.notifying ? qsTr("Stop notifying me about their posts")
                                     : qsTr("Notify me when they post")
        onTriggered: root.profile.toggleNotify()
    }
    MenuItem {
        id: featureItem
        text: root.profile.endorsedByMe ? qsTr("Don't feature on my profile")
                                        : qsTr("Feature on my profile")
        onTriggered: root.profile.toggleEndorse()
    }
    // G76 — Mastodon lists only people the reader follows.
    MenuItem {
        id: listItem
        text: qsTr("Add to a list…")
        onTriggered: root.app.requestListMembership(root.profile.accountId, root.profile.displayName)
    }
    MenuSeparator { id: followSeparator }

    MenuItem {
        id: messageItem
        text: qsTr("Message")
        onTriggered: root.messageRequested()
    }
    MenuItem {
        id: noteItem
        text: root.profile.note.length > 0 ? qsTr("Edit your private note")
                                           : qsTr("Add a private note")
        onTriggered: root.noteRequested()
    }
    MenuItem {
        id: removeFollowerItem
        text: qsTr("Remove from followers…")
        onTriggered: root.removeFollowerRequested()
    }
    MenuSeparator { id: addressSeparator }

    MenuItem {
        id: copyItem
        text: qsTr("Copy link to profile")
        onTriggered: root.media.copyLink(root.profile.profileUrl)
    }
    MenuItem {
        id: browserItem
        text: qsTr("Open in browser")
        onTriggered: root.app.openLinkInBrowser(root.profile.profileUrl)
    }

    MenuSeparator { id: moderationSeparator }
    MenuItem {
        id: muteItem
        text: root.profile.muting ? qsTr("Unmute") : qsTr("Mute…")
        onTriggered: root.profile.muting
                     ? root.profile.toggleMute()
                     : root.app.requestMuteAccount(root.profile.accountId,
                                                   root.profile.displayName)
    }
    MenuItem {
        id: blockItem
        text: root.profile.blocking ? qsTr("Unblock") : qsTr("Block…")
        onTriggered: root.profile.blocking
                     ? root.profile.toggleBlock()
                     : root.app.requestBlockAccount(root.profile.accountId,
                                                    root.profile.displayName)
    }
    MenuItem {
        id: blockServerItem
        text: qsTr("Block %1…").arg(Theme.plain(root.profile.remoteHost))
        onTriggered: root.blockServerRequested()
    }
    MenuItem {
        id: reportItem
        // 11 §2 — reporting is final from this side, so the sheet confirms
        // rather than this menu.
        text: qsTr("Report…")
        onTriggered: root.app.moderation.beginReport(root.profile.accountId,
                                                     root.profile.handle, [])
    }
}
