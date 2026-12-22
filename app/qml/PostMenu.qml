// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// G31 — the post menu, grouped as the web app and Apple group it: the post's
// address and words; what to do with the conversation; what only the author
// can do; and, last, what to do about the author. Every item acts by status
// id through the session. An item that cannot apply here is absent, not
// disabled. Delete, Block and Mute ask first: each federates and none can
// be taken back.
Menu {
    id: root

    required property var app
    required property var media
    required property string statusId
    required property string accountId
    required property string authorName
    required property string statusUrl
    required property string language
    required property bool translated
    required property bool edited
    required property bool muted
    required property bool pinned
    required property bool own
    /// G35 — the reader's own post that this one quotes, or "".
    property string quotedOwnId: ""
    required property var links
    /// The post announces an event, which can go into a calendar.
    property bool hasEvent: false
    /// What only Nextcloud Social says of the post (TimelineModel's `social`).
    property var social: ({})
    property bool hasMedia: false
    /// The reader is one of the people named in the picture.
    readonly property bool tagged: (root.social.tagged_people || []).some((p) => p.id === root.app.selfAccountId)
    /// Where the share sheet points from.
    required property Item shareAnchor

    readonly property bool hasUrl: root.statusUrl.length > 0
    readonly property bool hasLinks: root.links !== undefined && root.links !== null
                                     && root.links.length > 0

    // The menu is made for one opening (StatusRow builds it fresh each
    // time), so what does not apply to this post is taken out once, here: a
    // hidden MenuItem still leaves its padding behind.
    Component.onCompleted: {
        const drop = []
        if (!(root.media.canShare && root.hasUrl)) drop.push(shareItem)
        if (!root.hasUrl) drop.push(copyLinkItem, browserItem)
        if (!(root.app.translationAvailable && !root.translated && root.language.length > 0)) {
            drop.push(translateItem)
        }
        if (!root.translated) drop.push(originalItem)
        if (!root.edited) drop.push(historyItem)
        if (!root.app.signedIn) drop.push(muteConversationItem)
        if (!root.own) drop.push(ownSeparator, editItem, redraftItem, pinItem, deleteItem)
        if (!root.app.signedIn || root.own) drop.push(muteAuthorItem, blockAuthorItem, listAuthorItem)
        if (!root.app.signedIn) drop.push(filterItem, quoteItem)
        if (root.quotedOwnId.length === 0) drop.push(detachItem)
        const nextcloud = root.app.signedIn && root.app.isNextcloud()
        if (!nextcloud) drop.push(ncSeparator)
        if (!nextcloud || !root.hasEvent) drop.push(calendarItem)
        if (!nextcloud || !root.own || !root.hasMedia) drop.push(tagItem)
        if (!nextcloud || !root.tagged || root.own) drop.push(untagItem)
        if (!nextcloud || !root.social.can_hide) drop.push(hideReplyItem)
        if (!nextcloud || !root.social.interest) drop.push(fewerItem)
        if (!nextcloud || !root.own) drop.push(archiveItem, deliveryItem)
        if (!nextcloud || !root.own) { root.removeMenu(replyPolicyMenu); root.removeMenu(quotePolicyMenu) }
        // A separator with nothing under it before the next one goes too.
        const conversation = [translateItem, originalItem, historyItem, muteConversationItem]
        if (conversation.every((item) => drop.indexOf(item) >= 0)) {
            drop.push(conversationSeparator)
        }
        for (const item of drop) {
            root.removeItem(item)
        }
        if (!root.hasLinks) {
            root.removeMenu(linksMenu)
        }
    }

    MenuItem {
        text: qsTr("Open profile")
        onTriggered: root.app.openProfile(root.accountId)
    }

    MenuSeparator {}

    MenuItem {
        id: shareItem
        // The operating system's share sheet, where there is one (macOS).
        text: qsTr("Share…")
        onTriggered: root.media.share(root.statusUrl, root.shareAnchor)
    }
    // G77 — own posts only: the server takes no one else's.
    MenuItem {
        visible: root.own && root.app.collectionsAvailable
        height: visible ? implicitHeight : 0
        text: qsTr("Add to Collection…")
        onTriggered: root.app.addToCollection(root.statusId)
    }
    // G11 — with more than one account on this computer.
    MenuItem {
        visible: root.app.signedIn && root.app.accounts.count > 1
        height: visible ? implicitHeight : 0
        text: qsTr("As Another Account…")
        onTriggered: root.app.chooseActAs(root.statusId)
    }
    MenuItem {
        text: qsTr("Open in New Window")
        onTriggered: root.app.openInNewWindow(root.statusId)
    }
    MenuItem {
        text: qsTr("Share as Image…")
        onTriggered: root.app.shareAsImage(root.statusId)
    }
    MenuItem {
        id: copyLinkItem
        text: qsTr("Copy link to post")
        // A status with no url is one this server has not published a
        // permalink for; there is nothing to copy and the item says so by
        // being absent.
        onTriggered: root.media.copyLink(root.statusUrl)
    }
    MenuItem {
        text: qsTr("Copy text")
        onTriggered: root.app.copyText(root.statusId)
    }
    MenuItem {
        id: browserItem
        text: qsTr("Open in browser")
        onTriggered: root.app.openInBrowser(root.statusId)
    }
    Menu {
        id: linksMenu
        // Every web link the post holds, each to open or to copy: a click
        // on a link in the text routes it, and this is how to do the other
        // thing with it.
        title: qsTr("Links in this post")
        Instantiator {
            model: root.links
            delegate: Menu {
                id: linkMenu
                required property var modelData
                title: Theme.plain(linkMenu.modelData.title)
                MenuItem {
                    text: qsTr("Open link in browser")
                    onTriggered: root.app.openLinkInBrowser(linkMenu.modelData.url)
                }
                MenuItem {
                    text: qsTr("Copy link address")
                    onTriggered: root.media.copyLink(linkMenu.modelData.url)
                }
            }
            onObjectAdded: (index, object) => linksMenu.insertMenu(index, object as Menu)
            onObjectRemoved: (index, object) => linksMenu.removeMenu(object as Menu)
        }
    }

    MenuSeparator { id: conversationSeparator }

    MenuItem {
        id: translateItem
        // 10 §4 — the action exists only where the server can actually
        // translate this post's language into one the reader reads.
        text: qsTr("Translate")
        onTriggered: root.app.translateStatus(root.statusId)
    }
    MenuItem {
        id: originalItem
        text: qsTr("Show original")
        onTriggered: root.app.undoTranslation(root.statusId)
    }
    MenuItem {
        id: historyItem
        text: qsTr("Edit history")
        onTriggered: root.app.openEditHistory(root.statusId)
    }
    MenuItem {
        id: muteConversationItem
        // No more notifications from this conversation.
        text: root.muted ? qsTr("Unmute conversation") : qsTr("Mute conversation")
        onTriggered: root.app.toggleMuteConversation(root.statusId)
    }

    // ---- Your post ------------------------------------------------------
    MenuSeparator { id: ownSeparator }
    // G45 — change what it says, or take it down and write it again.
    MenuItem {
        id: editItem
        text: qsTr("Edit")
        onTriggered: root.app.editStatus(root.statusId)
    }
    MenuItem {
        id: redraftItem
        text: qsTr("Delete & redraft…")
        onTriggered: root.app.requestRedraft(root.statusId)
    }
    MenuItem {
        id: pinItem
        text: root.pinned ? qsTr("Unpin from profile") : qsTr("Pin to profile")
        onTriggered: root.app.togglePin(root.statusId)
    }
    MenuItem {
        id: deleteItem
        text: qsTr("Delete…")
        onTriggered: root.app.requestDelete(root.statusId)
    }

    // ---- About the author -----------------------------------------------
    MenuSeparator {}
    MenuItem {
        text: qsTr("Report post")
        enabled: root.app.signedIn
        onTriggered: root.app.report(root.statusId)
    }
    // G76 — the author into one of the reader's lists.
    MenuItem {
        id: listAuthorItem
        text: qsTr("Add %1 to a list…").arg(Theme.plain(root.authorName))
        onTriggered: root.app.requestListMembership(root.accountId, root.authorName)
    }
    // G40, G105 — Nextcloud Social's own, on its servers only.
    MenuSeparator { id: ncSeparator }
    MenuItem {
        id: fewerItem
        // On For you only: the server says there why it shows the post.
        text: qsTr("Show fewer like this")
        onTriggered: root.app.pages.forYou.showFewer(root.statusId)
    }
    MenuItem {
        id: hideReplyItem
        // In a conversation the reader began.
        text: root.social.hidden_by_author ? qsTr("Show reply again") : qsTr("Hide reply")
        onTriggered: root.app.pages.setReplyHidden(root.statusId, !root.social.hidden_by_author)
    }
    MenuItem {
        id: tagItem
        text: qsTr("Tag people…")
        onTriggered: root.app.pages.open("tag-people", { status: root.statusId,
                                                         people: root.social.tagged_people || [] })
    }
    MenuItem {
        id: untagItem
        text: qsTr("Take my name off this photo")
        onTriggered: root.app.pages.takeMyNameOff(root.statusId,
                         root.social.tagged_people.filter((p) => p.id !== root.app.selfAccountId))
    }
    MenuItem {
        id: archiveItem
        text: qsTr("Archive")
        onTriggered: {
            const call = root.app.api("POST", "api/pixelfed/v1/archive/add/" + root.statusId)
            call.finished.connect((ok) => root.app.toast(ok ? qsTr("Archived: only you can see it now")
                                                            : qsTr("Couldn't archive the post")))
        }
    }
    MenuItem {
        id: deliveryItem
        text: qsTr("Where it went…")
        onTriggered: root.app.pages.open("delivery", { status: root.statusId })
    }
    // Who may answer and who may quote the reader's own post, from now on:
    // neither takes back what is there already.
    component PolicyMenu: Menu {
        id: policyMenu
        required property string field
        required property string current
        required property var choices
        Repeater {
            model: policyMenu.choices
            delegate: MenuItem {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: modelData.key === policyMenu.current
                onTriggered: root.app.pages.setInteractionPolicy(root.statusId, policyMenu.field, modelData.key)
            }
        }
    }
    PolicyMenu {
        id: replyPolicyMenu
        title: qsTr("Who can reply")
        field: "reply_policy"
        current: root.social.reply_policy || "everyone"
        choices: [{ key: "everyone", label: qsTr("Everyone") },
                  { key: "followers", label: qsTr("Your followers") },
                  { key: "following", label: qsTr("People you follow") },
                  { key: "mentioned", label: qsTr("Only people you mention") },
                  { key: "nobody", label: qsTr("Nobody") }]
    }
    PolicyMenu {
        id: quotePolicyMenu
        title: qsTr("Who may quote this")
        field: "quote_approval_policy"
        // The post says who is let through at once: nobody is an empty list.
        current: !root.social.quote_approval ? "" : root.social.quote_approval.automatic[0] || "nobody"
        choices: [{ key: "public", label: qsTr("Anybody") },
                  { key: "followers", label: qsTr("People who follow me") },
                  { key: "nobody", label: qsTr("Nobody but me") }]
    }
    MenuItem {
        id: calendarItem
        text: qsTr("Add to Nextcloud Calendar")
        onTriggered: root.app.pages.importEvent(root.statusId)
    }
    // G35 — quoting, and who quoted.
    MenuItem {
        id: quoteItem
        text: qsTr("Quote…")
        onTriggered: root.app.quoteStatus(root.statusId)
    }
    MenuItem {
        text: qsTr("Quotes of this post")
        onTriggered: root.app.openQuotes(root.statusId)
    }
    MenuItem {
        id: detachItem
        text: qsTr("Remove my post from this quote")
        onTriggered: root.app.requestDetachQuote(root.quotedOwnId, root.statusId)
    }
    // G79 — this one post out of sight, through a filter.
    MenuItem {
        id: filterItem
        text: qsTr("Filter this post…")
        onTriggered: root.app.requestFilterPost(root.statusId)
    }
    MenuItem {
        id: muteAuthorItem
        text: qsTr("Mute %1…").arg(Theme.plain(root.authorName))
        onTriggered: root.app.requestMuteAuthor(root.statusId)
    }
    MenuItem {
        id: blockAuthorItem
        text: qsTr("Block %1…").arg(Theme.plain(root.authorName))
        onTriggered: root.app.requestBlockAuthor(root.statusId)
    }
}
