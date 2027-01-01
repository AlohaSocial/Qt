// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §4 — the row. Static structure; every conditional part is a Loader with
// `active` bound, never a Component recreated per change. No JavaScript in a
// binding path: every formatted value arrives as a model role.
//
// The same row draws every list, the thread included (G30): the thread sets
// the few properties below that only it uses.
Item {
    id: root

    required property int index
    required property string statusId
    required property string authorName
    required property string authorNameStyled
    required property bool   authorBot
    required property string handle
    required property string avatarInitials
    required property int    avatarHue
    required property string avatarUrl
    required property string timeAgo
    required property string contentStyled
    required property string contentPlain
    required property string spoilerText
    required property bool   hasContentWarning
    /// G78 — "warn" folds the post behind its filter's title; "hide" takes
    /// it out of the list.
    required property string filterAction
    required property string filterTitle
    required property string contextKind
    required property string contextText
    required property string repliesCount
    required property string reblogsCount
    required property string favouritesCount
    required property int    favouritesNumber
    required property int    reblogsNumber
    required property bool   favourited
    required property bool   reblogged
    required property bool   bookmarked
    required property int    attachmentCount
    required property var    attachments
    required property bool   sensitive
    required property string accountId
    required property string statusUrl
    required property string language
    /// G44 — {name, when, location, status, participationUrl, …}, or {}.
    required property var event
    /// What only Nextcloud Social says of the post: {place, tagged_people,
    /// interest, …}, each only where it says something.
    required property var social
    required property var    poll
    required property string translationAttribution
    required property bool   edited
    required property string editedAtText
    required property string createdAtText
    required property bool   pinned
    required property bool   muted
    required property var    card
    required property var    quote
    required property string application
    required property string applicationUrl
    required property var    links
    /// G34 — [{name, count, me, url}]
    required property var    reactions
    /// G15 — "You're caught up" above this row: the post the read marker
    /// stood on when the visit began, with newer posts above it.
    required property bool   caughtUpAbove

    // ---- What only the thread sets. G30. -------------------------------
    /// Indentation steps, each with a thread line.
    property int threadIndent: 0
    /// The post the thread is about: raised, and with its details and the
    /// reply field under it.
    property bool focusedPost: false
    /// The context line ("Replying to …") says nothing a thread does not
    /// already show.
    property bool showsContext: true
    /// "Show N more replies" after this row: [{key, count}].
    property var threadFolds: []
    signal foldRequested(string key)

    // 05 §4 — the row acts on its post itself, by id, through the session:
    // like, boost, bookmark, reply, report, translate, vote, links, the post
    // menu and the author's profile behave the same in every list that
    // shows a row. Only the two things that depend on where the row sits go
    // to the pane: opening the thread and opening the media viewer.
    signal openRequested(string id)
    signal mediaRequested(var attachments, int index, string author)

    // Held once here so the bindings below read typed members rather than
    // reaching for the context property each time.
    readonly property var app: session
    readonly property var prefs: settings
    readonly property var media: mediaActions

    // The preference changes instantly, but Nextcloud redacts the counts
    // from cached posts. Do not display them until this row has fresh data.
    property bool countsReady: false
    readonly property bool wantsCounts: Theme.showCounts && root.visible
    function updateCounts() {
        if (!root.app) return
        root.countsReady = root.app.statusCountsReady(root.statusId)
        if (root.wantsCounts && !root.countsReady)
            root.app.requestStatusCounts(root.statusId)
    }
    onStatusIdChanged: updateCounts()
    onWantsCountsChanged: updateCounts()
    Component.onCompleted: updateCounts()
    Connections {
        target: root.app
        function onStatusCountsReset() { root.updateCounts() }
        function onStatusCountsRefreshed(id) {
            if (id === root.statusId) root.countsReady = root.app.statusCountsReady(id)
        }
    }

    /// The reader's own post: Pin and Delete, not Block and Mute.
    readonly property bool own: root.app.signedIn && root.accountId.length > 0
                                && root.accountId === root.app.selfAccountId

    // The reader's toggle of this post's content warning and sensitive
    // media. Settings → Reading decides where each starts.
    property bool cwToggled: false
    property bool mediaRevealed: false
    readonly property bool cwExpanded:
        root.prefs.alwaysExpandContentWarnings !== root.cwToggled
    readonly property bool bodyShown: !root.hasContentWarning || root.cwExpanded
    readonly property bool mediaCovered:
        root.sensitive && !root.prefs.alwaysShowSensitiveMedia && !root.mediaRevealed

    // A reused delegate is a different post: what the reader opened on the
    // last one does not carry over.
    ListView.onReused: { root.cwToggled = false; root.mediaRevealed = false; root.filterRevealed = false }

    property bool filterRevealed: false
    /// Put away by the author of the conversation: collapsed, not gone.
    readonly property bool putAway: !!root.social && !!root.social.hidden_by_author
    readonly property bool filterFolded: (root.filterAction === "warn" || root.putAway) && !root.filterRevealed
    visible: root.filterAction !== "hide"

    readonly property int indentStep: 14
    readonly property int dividerHeight: root.caughtUpAbove ? caughtUp.implicitHeight : 0
    implicitHeight: root.filterAction === "hide" ? 0
                  : root.filterFolded ? filterFold.implicitHeight + Theme.s3 * 2 + root.dividerHeight
                  : layout.implicitHeight + Theme.rowPad * 2 + root.dividerHeight
    width: ListView.view ? ListView.view.width : 600

    // One accessibility element for the whole row, as 12 §3 requires: the
    // action row is exposed through named actions, not six focusable children.
    Accessible.role: Accessible.ListItem
    // What is folded away is not read out either, only why it is.
    readonly property string spokenText: {
        if (root.filterFolded) return qsTr("Filtered: %1").arg(root.filterTitle)
        const parts = []
        if (root.hasContentWarning) parts.push(qsTr("Content warning: %1").arg(root.spoilerText))
        if (root.bodyShown) {
            parts.push(root.contentPlain)
            if (root.attachmentCount > 0 && root.mediaCovered) parts.push(qsTr("Sensitive media, covered"))
        }
        return parts.filter((s) => s.length > 0).join(", ")
    }
    Accessible.name: root.authorName + ", " + root.timeAgo + ", " + root.spokenText
    Accessible.onPressAction: root.openRequested(root.statusId)
    Accessible.focused: root.keyboardCurrent

    // G15 — where the last visit stopped reading. Muted, a line and a few
    // words, as the web app's divider.
    RowLayout {
        id: caughtUp
        visible: root.caughtUpAbove
        anchors { left: parent.left; right: parent.right; top: parent.top
                  leftMargin: Theme.s4; rightMargin: Theme.s4 }
        height: implicitHeight
        spacing: Theme.s2
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
        Text {
            topPadding: Theme.s2
            bottomPadding: Theme.s2
            text: qsTr("You're caught up")
            color: Theme.tertiaryLabel
            font.pointSize: Theme.caption
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
    }

    // G78 — folded by a filter: the filter's name and the way to read it
    // anyway, as the web app shows it.
    RowLayout {
        id: filterFold
        visible: root.filterFolded
        z: 3
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                  verticalCenterOffset: root.dividerHeight / 2
                  leftMargin: Theme.s4; rightMargin: Theme.s4 }
        spacing: Theme.s2
        Icon { name: root.putAway ? "eye-off" : "filter"; fallback: "⧩"; size: 14; color: Theme.tertiaryLabel }
        Text {
            Layout.fillWidth: true
            text: root.putAway ? qsTr("Reply hidden by the author") : qsTr("Filtered: %1").arg(root.filterTitle)
            textFormat: Text.PlainText
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            elide: Text.ElideRight
        }
        Button {
            text: root.putAway ? qsTr("Show") : qsTr("Show anyway")
            flat: true
            onClicked: root.filterRevealed = true
        }
        Button {
            visible: root.putAway && !!root.social.can_hide
            text: qsTr("Unhide")
            Accessible.name: qsTr("Show this reply to everybody again")
            flat: true
            onClicked: root.app.pages.setReplyHidden(root.statusId, false)
        }
    }

    Rectangle {
        anchors { fill: parent; topMargin: root.dividerHeight }
        visible: !root.filterFolded
        color: root.focusedPost ? Theme.surfaceRaised
                                : hover.hovered ? Theme.surface : "transparent"
        Behavior on color { enabled: !Theme.reduceMotion
                            ColorAnimation { duration: Theme.fast } }
    }
    HoverHandler { id: hover }

    // 05 §4 — clicking the row opens the thread. The action row and links
    // take their clicks first, so this only fires on the body.
    TapHandler {
        onTapped: {
            // G02 — the clicked row is where the keys go on from.
            if (root.ListView.view) {
                root.ListView.view.currentIndex = root.index
                root.ListView.view.forceActiveFocus()
            }
            root.openRequested(root.statusId)
        }
        gesturePolicy: TapHandler.ReleaseWithinBounds
    }
    // A right-click (Ctrl+click on a Mac) opens the post's menu where it was
    // clicked — what every desktop's lists do, and Android's long press.
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: root.openMenu(true)
    }
    /// The "More actions" menu, at the pointer or under its button.
    function openMenu(atPointer: bool) {
        if (root.statusId.length === 0) return
        overflow.open(atPointer)
    }

    // G02, G109 — the row the keys act on, while its list has the keyboard.
    readonly property bool keyboardCurrent: root.ListView.isCurrentItem && root.ListView.view !== null
                                            && root.ListView.view.activeFocus
    Rectangle {
        visible: root.keyboardCurrent
        z: 4
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom
                  topMargin: root.dividerHeight + Theme.s2; bottomMargin: Theme.s2 }
        width: 3
        radius: 1.5
        color: Theme.accent
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    // The thread line, one per indentation step.
    Repeater {
        model: root.threadIndent
        delegate: Rectangle {
            required property int index
            x: Theme.s4 + index * root.indentStep + 4
            width: 1
            height: root.height
            color: Theme.separator
        }
    }

    ColumnLayout {
        id: layout
        visible: !root.filterFolded
        anchors {
            fill: parent
            margins: Theme.s4
            topMargin: Theme.rowPad + root.dividerHeight
            bottomMargin: Theme.rowPad
            leftMargin: Theme.s4 + root.threadIndent * root.indentStep
        }
        spacing: Theme.s2

        // Context line: boost attribution, a pinned post, or whom a reply
        // answers. One line, never two.
        RowLayout {
            Layout.fillWidth: true
            visible: root.showsContext && root.contextKind.length > 0
            spacing: Theme.s2
            Icon {
                name: root.contextKind === "boost" ? "boost"
                    : root.contextKind === "reply" ? "reply"
                    : root.contextKind === "interest" ? "search" : "pin"
                fallback: root.contextKind === "boost" ? "↻"
                        : root.contextKind === "reply" ? "↩"
                        : root.contextKind === "interest" ? "⌕" : "▴"
                color: root.contextKind === "boost" ? Theme.boost : Theme.tertiaryLabel
                size: 13
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.contextText
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s3

            Avatar {
                initials: root.avatarInitials
                hue: root.avatarHue
                source: root.avatarUrl
                Layout.alignment: Qt.AlignTop
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.s2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Text {
                        // The display name with its custom emoji.
                        text: root.authorNameStyled
                        textFormat: Text.StyledText
                        color: Theme.label
                        font.pointSize: Theme.body
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.maximumWidth: 240
                        Accessible.name: root.authorName
                    }
                    Icon {
                        visible: root.authorBot
                        name: "settings"
                        fallback: "⚙"
                        color: Theme.tertiaryLabel
                        size: 13
                        Accessible.role: Accessible.StaticText
                        Accessible.name: qsTr("Automated account")
                        HoverHandler { id: botHover }
                        ToolTip.visible: botHover.hovered
                        ToolTip.text: qsTr("Automated account")
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: root.handle
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: root.timeAgo
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        // G110 — the post's address drags out from its time.
                        DragOut { anchors.fill: parent; url: root.statusUrl; title: root.authorName }
                    }
                    // G37 — edited since it was posted; a click shows how.
                    Icon {
                        visible: root.edited
                        name: "edit"
                        fallback: "✎"
                        color: Theme.tertiaryLabel
                        size: 13
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Edited")
                        Accessible.description: qsTr("Shows the edit history")
                        HoverHandler { id: editedHover; cursorShape: Qt.PointingHandCursor }
                        ToolTip.visible: editedHover.hovered
                        ToolTip.text: qsTr("Edited — show the edit history")
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.app.openEditHistory(root.statusId) }
                        KeyboardPress { outset: 4; onPressed: root.app.openEditHistory(root.statusId) }
                    }
                }

                // A content warning collapses the body and the media, both.
                Loader {
                    Layout.fillWidth: true
                    active: root.hasContentWarning
                    visible: active
                    sourceComponent: Rectangle {
                        implicitHeight: cwRow.implicitHeight + Theme.s2 * 2
                        radius: Theme.radius
                        color: Theme.accentMuted
                        RowLayout {
                            id: cwRow
                            anchors { fill: parent; margins: Theme.s2 }
                            spacing: Theme.s2
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: root.spoilerText
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                wrapMode: Text.Wrap
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: root.cwExpanded ? qsTr("Hide") : qsTr("Show")
                                color: Theme.accent
                                font.pointSize: Theme.caption
                                font.bold: true
                                Accessible.role: Accessible.Button
                                Accessible.name: text
                                KeyboardPress { clicks: true; onPressed: root.cwToggled = !root.cwToggled }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                            }
                        }
                    }
                }

                // 01 §3 — Text.StyledText, never Text.RichText: the latter is
                // QTextDocument-backed and far too slow for a scrolling list.
                Text {
                    id: body
                    Layout.fillWidth: true
                    visible: root.bodyShown
                    text: root.contentStyled
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    color: Theme.label
                    font.pointSize: Theme.body
                    font.family: Theme.bodyFamily
                    lineHeight: Theme.serifBody ? 1.32 : 1.25
                    // 05 §5 — the parser resolved this at parse time; the
                    // session finds the row by its post, in whichever list
                    // holds it, and routes it: profile, tag, thread or
                    // browser.
                    onLinkActivated: (href) => root.app.activateStatusLink(root.statusId, href)
                    linkColor: Theme.accent
                    HoverHandler {
                        cursorShape: body.hoveredLink.length > 0
                                     ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }
                }

                // G44 — the event the post announces. Few posts do: the card
                // is made for those alone.
                Loader {
                    Layout.fillWidth: true
                    active: root.event !== undefined && root.event !== null
                            && root.event.name !== undefined
                    visible: active && root.bodyShown
                    sourceComponent: EventCard {
                        event: root.event || ({})
                        statusId: root.statusId
                        statusUrl: root.statusUrl
                        app: root.app
                    }
                }

                // 10 §4 — translated text is attributed and reversible. A
                // person should know where their words went, and be able to
                // put them back.
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.translationAttribution.length > 0
                    spacing: Theme.s2
                    Text {
                        textFormat: Text.PlainText
                        text: root.translationAttribution
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        font.italic: true
                    }
                    Text {
                        text: qsTr("Show original")
                        color: Theme.accent
                        font.pointSize: Theme.caption
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        KeyboardPress { clicks: true; onPressed: root.app.undoTranslation(root.statusId) }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                    Item { Layout.fillWidth: true }
                }

                // 05 §4 — the poll, where there is one. G36: an open poll can
                // be read again.
                PollView {
                    Layout.fillWidth: true
                    visible: root.poll !== undefined && root.poll !== null && root.bodyShown
                    poll: root.poll
                    canRefresh: root.app.connected
                    onVote: (pollId, choices) => root.app.voteInPoll(pollId, choices)
                    onRefreshRequested: (pollId) => root.app.refreshPoll(pollId)
                }

                // G33 — every attachment. Sensitive media obeys the reading
                // policy: covered with its blurhash, one click reveals.
                Loader {
                    Layout.fillWidth: true
                    active: root.attachmentCount > 0 && root.bodyShown
                    visible: active
                    sourceComponent: MediaGrid {
                        attachments: root.attachments
                        covered: root.mediaCovered
                        onRevealRequested: root.mediaRevealed = true
                        onOpenRequested: (i) => root.mediaRequested(root.attachments, i,
                                                                    root.authorName)
                    }
                }

                // Where it was made and who is in the picture, on Nextcloud
                // Social.
                Loader {
                    Layout.fillWidth: true
                    active: !!root.social && (!!root.social.tagged_people || !!root.social.place) && root.bodyShown
                    visible: active
                    sourceComponent: PostExtras { social: root.social }
                }

                // G32 — the page the post links to, where it has no media.
                Loader {
                    Layout.fillWidth: true
                    active: root.card !== undefined && root.card !== null && root.bodyShown
                    visible: active
                    sourceComponent: LinkCard {
                        card: root.card
                        covered: root.mediaCovered
                        onRevealRequested: root.mediaRevealed = true
                        onActivated: (url) => root.app.openUrl(url)
                    }
                }

                // G32 — the post it quotes: drawn, fetched, or explained.
                Loader {
                    Layout.fillWidth: true
                    active: root.quote !== undefined && root.quote !== null && root.bodyShown
                    visible: active && root.quote.state !== "loading"
                    sourceComponent: !root.quote ? null
                                   : root.quote.state === "shown" ? quoteCard
                                   : root.quote.state === "notice" ? quoteNotice
                                   : quoteFetch
                }
                Component {
                    id: quoteCard
                    QuoteCard {
                        quote: root.quote
                        showSensitive: root.prefs.alwaysShowSensitiveMedia
                        onOpenRequested: (id) => root.app.openThread(id)
                    }
                }
                Component {
                    id: quoteNotice
                    Text {
                        textFormat: Text.PlainText
                        text: root.quote.notice
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
                Component {
                    id: quoteFetch
                    // Only the id came: the session fetches the post once.
                    Item { Component.onCompleted: root.app.loadQuote(root.statusId) }
                }

                // G34 — the reactions, each a chip that adds or takes back
                // the reader's own.
                Flow {
                    Layout.fillWidth: true
                    visible: root.reactions !== undefined && root.reactions.length > 0
                    spacing: Theme.s1
                    Repeater {
                        model: root.reactions
                        delegate: Rectangle {
                            id: chip
                            required property var modelData
                            implicitWidth: chipRow.implicitWidth + Theme.s3
                            implicitHeight: 24
                            radius: 12
                            color: chip.modelData.me ? Theme.accentMuted : Theme.controlFill
                            border.width: chip.modelData.me ? 1 : 0
                            border.color: Theme.accent
                            Row {
                                id: chipRow
                                anchors.centerIn: parent
                                spacing: 4
                                Image {
                                    visible: chip.modelData.url.length > 0
                                    source: chip.modelData.url
                                    width: 16; height: 16
                                    sourceSize: Qt.size(32, 32)
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    visible: chip.modelData.url.length === 0
                                    textFormat: Text.PlainText
                                    text: chip.modelData.name
                                    font.pointSize: Theme.footnote
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: chip.modelData.count
                                    color: chip.modelData.me ? Theme.accent : Theme.secondaryLabel
                                    font.pointSize: Theme.caption
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.app.toggleReaction(root.statusId, chip.modelData.name) }
                            KeyboardPress { onPressed: root.app.toggleReaction(root.statusId, chip.modelData.name) }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("%1, %2").arg(chip.modelData.name).arg(chip.modelData.count)
                            Accessible.checked: chip.modelData.me
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s4
                    Accessible.role: Accessible.Grouping

                    ActionButton {
                        icon: "reply"; glyph: "↩"; count: Theme.showCounts && root.countsReady ? root.repliesCount : ""
                        description: qsTr("Reply")
                        onTriggered: root.app.reply(root.statusId)
                    }
                    ActionButton {
                        icon: "boost"; glyph: "↻"; count: Theme.showCounts && root.countsReady ? root.reblogsCount : ""
                        celebrates: true
                        active: root.reblogged; activeColor: Theme.boost
                        description: root.reblogged ? qsTr("Undo boost") : qsTr("Boost")
                        onTriggered: root.app.toggleBoost(root.statusId)
                    }
                    ActionButton {
                        icon: "like"; activeIcon: "like-filled"; glyph: "★"; count: Theme.showCounts && root.countsReady ? root.favouritesCount : ""
                        celebrates: true
                        active: root.favourited; activeColor: Theme.favourite
                        description: root.favourited ? qsTr("Remove from favorites") : qsTr("Favorite")
                        onTriggered: root.app.toggleFavourite(root.statusId)
                    }
                    ActionButton {
                        icon: "bookmark"; activeIcon: "bookmark-filled"; glyph: "⚑"
                        active: root.bookmarked; activeColor: Theme.bookmark
                        description: root.bookmarked ? qsTr("Remove bookmark")
                                                     : qsTr("Bookmark")
                        onTriggered: root.app.toggleBookmark(root.statusId)
                    }
                    Item { Layout.fillWidth: true }

                    // 05 §4 — everything that is not one of the four primary
                    // actions lives here rather than crowding the row.
                    // G34 — where the server takes reactions.
                    ActionButton {
                        visible: root.app.reactionsAvailable
                        icon: "emoji"; glyph: "☺"
                        description: qsTr("Add a reaction")
                        onTriggered: reactionPicker.popup()
                        Menu {
                            id: reactionPicker
                            Repeater {
                                model: ["👍", "❤️", "😂", "😮", "😢", "🎉"]
                                delegate: MenuItem {
                                    required property string modelData
                                    text: modelData
                                    onTriggered: root.app.toggleReaction(root.statusId, modelData)
                                }
                            }
                        }
                    }
                    ActionButton {
                        id: moreButton
                        icon: "more"; glyph: "⋯"
                        description: qsTr("More actions")
                        onTriggered: overflow.open(false)
                    }
                    Loader {
                        id: overflow
                        // Built when first asked for, not with every row.
                        active: false
                        // Made fresh for each opening, so it always
                        // describes the post this (reused) row shows now.
                        function open(atPointer: bool) {
                            overflow.active = false
                            overflow.active = true
                            if (atPointer) (overflow.item as PostMenu).popup()
                            else (overflow.item as PostMenu).popup(moreButton, 0, moreButton.height)
                        }
                        sourceComponent: PostMenu {
                            app: root.app
                            media: root.media
                            statusId: root.statusId
                            accountId: root.accountId
                            authorName: root.authorName
                            statusUrl: root.statusUrl
                            language: root.language
                            translated: root.translationAttribution.length > 0
                            edited: root.edited
                            muted: root.muted
                            pinned: root.pinned
                            own: root.own
                            links: root.links
                            social: root.social || ({})
                            hasMedia: root.attachmentCount > 0
                            hasEvent: root.event !== undefined && root.event !== null
                                      && root.event.name !== undefined
                            quotedOwnId: root.quote && root.quote.accountId !== undefined
                                         && root.quote.accountId === root.app.selfAccountId
                                         ? root.quote.statusId : ""
                            shareAnchor: moreButton
                        }
                    }
                }

                // G30 — under the post the thread is about.
                Loader {
                    Layout.fillWidth: true
                    active: root.focusedPost
                    visible: active
                    sourceComponent: PostDetail {
                        app: root.app
                        statusId: root.statusId
                        authorName: root.authorName
                        createdAtText: root.createdAtText
                        application: root.application
                        applicationUrl: root.applicationUrl
                        editedAtText: root.editedAtText
                        favouritesNumber: Theme.showCounts && root.countsReady ? root.favouritesNumber : 0
                        reblogsNumber: Theme.showCounts && root.countsReady ? root.reblogsNumber : 0
                    }
                }
            }
        }

        // 05 §5 — the replies folded after this one.
        Repeater {
            model: root.threadFolds
            delegate: Text {
                id: fold
                required property var modelData
                Layout.topMargin: Theme.s1
                textFormat: Text.PlainText
                text: qsTr("Show %n more reply(s)", "", fold.modelData.count)
                color: Theme.accent
                font.pointSize: Theme.footnote
                Accessible.role: Accessible.Button
                Accessible.name: fold.text
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                KeyboardPress { clicks: true; onPressed: root.foldRequested(fold.modelData.key) }
            }
        }
    }
}
