// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// 05 §6 — header, relationship, tabs. The header scrolls with the list
// rather than pinning: a desktop window is tall enough that a sticky header
// costs more than it buys, and the tab bar is what has to stay reachable.
// G59 — pinned posts, featured hashtags, "Followed by …", a moved account,
// the private note, the people you feature. G60 — the ⋯ menu. G61 — the web
// app's tabs. G58 — Edit profile on your own.
Item {
    id: root
    /// GNOME: room for the window buttons at the header's end.
    property int trailingInset: 0
    /// Room for them at its start, where no sidebar is beside it.
    property int leadingInset: 0
    function focusList() { list.forceActiveFocus() }

    readonly property var app: session
    readonly property var profile: root.app.profile
    readonly property var media: mediaActions

    signal openStatus(string statusId)
    signal openMedia(var attachments, int index, string author)
    /// G58 — the shell opens the editor over the window.
    signal editProfileRequested()
    /// G60 — a direct message to them, in the composer.
    signal messageRequested(string handle)

    /// One small rounded label, for the facts a reader acts on.
    component Badge: Rectangle {
        id: badge
        property string text: ""
        implicitWidth: badgeText.implicitWidth + Theme.s2 * 2
        implicitHeight: badgeText.implicitHeight + 4
        radius: height / 2
        color: Theme.surfaceRaised
        Text {
            id: badgeText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: badge.text
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
        }
    }

    // -- The profile, with the list of people pushed over it when open. ------
    Item {
        anchors.fill: parent
        visible: !root.profile.peopleOpen

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Back to wherever this was opened from.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Theme.headerHeight
                color: Theme.background
                HeaderBarArea { anchors.fill: parent }
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.s3 + root.leadingInset
                              rightMargin: Theme.s3 + root.trailingInset }
                    spacing: Theme.s2
                    ToolButton {
                        text: "‹"
                        contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                        onClicked: root.profile.close()
                        Accessible.name: qsTr("Close profile")
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.profile.displayName
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        id: moreButton
                        objectName: "profileMoreButton"
                        text: "⋯"
                        contentItem: Icon { name: "more"; fallback: "⋯"; size: 16; color: Theme.label }
                        visible: root.profile.accountId.length > 0
                        onClicked: {
                            // Made for one opening, like the post menu.
                            menuLoader.active = false
                            menuLoader.active = true
                            const menu = menuLoader.item as ProfileMenu
                            menu.popup(moreButton, 0, moreButton.height)
                        }
                        Accessible.name: qsTr("More actions")
                        Loader {
                            id: menuLoader
                            active: false
                            sourceComponent: ProfileMenu {
                                app: root.app
                                profile: root.profile
                                media: root.media
                                onNoteRequested: noteDialog.open()
                                onRemoveFollowerRequested: removeFollowerConfirm.open()
                                onBlockServerRequested: blockServerConfirm.open()
                                onMessageRequested: root.messageRequested(root.profile.handle)
                            }
                        }
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right
                              bottom: parent.bottom }
                    height: 1
                    color: Theme.separator
                }
            }

            ListView {
                id: list

                // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.

                activeFocusOnTab: true

                currentIndex: -1

                Keys.onPressed: (event) => { if (ListKeys.handle(list, event, session)) event.accepted = true }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.profile.timeline
                reuseItems: true
                cacheBuffer: height * 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                onContentYChanged: {
                    // Read before the header grows: its extras arrive after
                    // the account, and a reader at the top stays there.
                    list.wasAtTop = list.contentY <= list.originY + 4
                    if (count > 0
                        && indexAt(contentX, contentY + height) >= count - 10) {
                        root.profile.loadOlder()
                    }
                }
                property bool wasAtTop: true
                Connections {
                    target: root.profile
                    function onOpened() {
                        list.wasAtTop = true
                        list.positionViewAtBeginning()
                    }
                }

                header: ColumnLayout {
                    width: list.width
                    spacing: 0
                    onImplicitHeightChanged: if (list.wasAtTop) list.positionViewAtBeginning()

                    // 05 §6 — the header image, at a fixed 3:1, cropped.
                    // A profile with no header gets the accent wash rather
                    // than a grey hole.
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: width / 3
                        clip: true
                        color: Theme.accentMuted
                        Image {
                            anchors.fill: parent
                            source: root.profile.headerUrl
                            visible: root.profile.headerUrl.length > 0
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: -32
                        spacing: Theme.s3

                        Avatar {
                            initials: root.profile.avatarInitials
                            hue: root.profile.avatarHue
                            source: root.profile.avatarUrl
                            size: 72
                            border.width: 3
                            border.color: Theme.background
                        }
                        Item { Layout.fillWidth: true }

                        Button {
                            Layout.alignment: Qt.AlignBottom
                            visible: root.profile.isSelf && root.app.signedIn
                            text: qsTr("Edit profile")
                            onClicked: root.editProfileRequested()
                        }
                        Button {
                            Layout.alignment: Qt.AlignBottom
                            visible: !root.profile.isSelf
                                     && root.profile.relationshipKnown
                                     && root.app.signedIn
                            text: root.profile.followButtonText
                            highlighted: !root.profile.following
                                         && !root.profile.requested
                                         && !root.profile.blocking
                            onClicked: {
                                // Unfollowing is easy to do by accident on a
                                // button that reads "Following", so it asks.
                                if (root.profile.following) {
                                    unfollowConfirm.open()
                                } else {
                                    root.profile.toggleFollow()
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        textFormat: Text.PlainText
                        text: root.profile.displayName
                        color: Theme.label
                        font.pointSize: Theme.title3
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        textFormat: Text.PlainText
                        text: root.profile.handle
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideRight
                    }
                    // The facts a reader acts on, each said rather than styled.
                    Flow {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s1
                        spacing: Theme.s1
                        visible: root.profile.locked || root.profile.bot
                                 || root.profile.followedBy || root.profile.blocking
                                 || root.profile.muting || root.profile.endorsedByMe
                        Badge { visible: root.profile.followedBy; text: qsTr("Follows you") }
                        Badge { visible: root.profile.locked; text: qsTr("Requires approval") }
                        Badge { visible: root.profile.bot; text: qsTr("Automated account") }
                        Badge {
                            visible: root.profile.endorsedByMe
                            text: qsTr("Featured on your profile")
                        }
                        Badge { visible: root.profile.blocking; text: qsTr("Blocked") }
                        Badge { visible: root.profile.muting; text: qsTr("Muted") }
                    }

                    // G59 — a moved account points to the new one.
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        visible: root.profile.movedHandle.length > 0
                        implicitHeight: movedRow.implicitHeight + Theme.s2 * 2
                        radius: Theme.radius
                        color: Theme.surface
                        RowLayout {
                            id: movedRow
                            anchors { fill: parent; margins: Theme.s2 }
                            spacing: Theme.s2
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: qsTr("This account has moved to %1.")
                                          .arg(root.profile.movedHandle)
                                color: Theme.label
                                font.pointSize: Theme.caption
                                wrapMode: Text.Wrap
                            }
                            Button {
                                flat: true
                                text: qsTr("Open the new account")
                                onClicked: root.profile.openAccount(root.profile.movedAccountId)
                            }
                        }
                    }

                    // G59/G60 — the reader's private note, which only they see.
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        visible: root.profile.note.length > 0
                        implicitHeight: noteColumn.implicitHeight + Theme.s2 * 2
                        radius: Theme.radius
                        color: Theme.translucent(Theme.accent, 0.08)
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Your private note: %1. Edit").arg(root.profile.note)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: noteDialog.open() }
                        KeyboardPress { onPressed: noteDialog.open() }
                        ColumnLayout {
                            id: noteColumn
                            anchors { fill: parent; margins: Theme.s2 }
                            spacing: 2
                            Text {
                                text: qsTr("Your private note")
                                color: Theme.secondaryLabel
                                font.pointSize: Theme.caption
                            }
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: root.profile.note
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        visible: text.length > 0
                        text: root.profile.noteStyled
                        textFormat: Text.StyledText
                        color: Theme.label
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                        linkColor: Theme.accent
                                onLinkActivated: (link) => root.app.activateLink(link, "url")
                    }

                    // 05 §6 — the field table. "Verified" is the server's
                    // claim; this app never checks a rel=me itself.
                    Repeater {
                        model: root.profile.fields
                        delegate: RowLayout {
                            id: fieldRow
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.s4
                            Layout.rightMargin: Theme.s4
                            Layout.topMargin: Theme.s1
                            spacing: Theme.s2
                            Text {
                                Layout.preferredWidth: 90
                                textFormat: Text.PlainText
                                text: fieldRow.modelData.name
                                color: Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: fieldRow.modelData.value
                                textFormat: Text.StyledText
                                color: fieldRow.modelData.verified ? Theme.boost : Theme.label
                                font.pointSize: Theme.caption
                                elide: Text.ElideRight
                                linkColor: Theme.accent
                                onLinkActivated: (link) => root.app.activateLink(link, "url")
                            }
                            Icon {
                                visible: fieldRow.modelData.verified
                                name: "check"
                                fallback: "✓"
                                color: Theme.boost
                                size: 14
                            }
                        }
                    }

                    // G59 — "Followed by …, who you follow".
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        visible: root.profile.familiarText.length > 0
                        spacing: Theme.s2
                        Row {
                            spacing: -6
                            Repeater {
                                model: root.profile.familiarFaces
                                delegate: Avatar {
                                    required property var modelData
                                    initials: modelData.initials
                                    hue: modelData.hue
                                    source: modelData.avatarUrl
                                    size: 20
                                    border.width: 1
                                    border.color: Theme.background
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: root.profile.familiarText
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                            wrapMode: Text.Wrap
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s3
                        spacing: Theme.s4

                        ProfileCount {
                            value: root.profile.statusesCount
                            label: qsTr("Posts")
                        }
                        ProfileCount {
                            value: root.profile.followingCount
                            label: qsTr("Following")
                            clickable: true
                            onActivated: root.profile.showFollowing()
                        }
                        ProfileCount {
                            value: root.profile.followersCount
                            label: qsTr("Followers")
                            clickable: true
                            onActivated: root.profile.showFollowers()
                        }
                        Item { Layout.fillWidth: true }
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s1
                        visible: text.length > 0
                        textFormat: Text.PlainText
                        text: root.profile.joinedText
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }

                    // G59 — featured hashtags; one narrows Posts to it.
                    Flow {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s2
                        readonly property bool editable: root.profile.isSelf && session.pages.available
                        visible: root.profile.featuredTags.length > 0 || editable
                        spacing: Theme.s1
                        Repeater {
                            model: root.profile.featuredTags
                            delegate: Rectangle {
                                id: chip
                                required property string modelData
                                implicitWidth: chipText.implicitWidth + Theme.s2 * 2
                                implicitHeight: chipText.implicitHeight + 6
                                radius: height / 2
                                color: root.profile.tagFilter === chip.modelData
                                       ? Theme.translucent(Theme.hashtag, 0.18)
                                       : Theme.translucent(Theme.hashtag, 0.08)
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Featured hashtag %1").arg(chip.modelData)
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: root.profile.tagFilter = chip.modelData }
                                KeyboardPress { onPressed: root.profile.tagFilter = chip.modelData }
                                Text {
                                    id: chipText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: "#" + chip.modelData
                                    color: Theme.hashtag
                                    font.pointSize: Theme.caption
                                }
                            }
                        }
                        Button {
                            visible: parent.editable
                            text: root.profile.featuredTags.length > 0 ? qsTr("Edit…") : qsTr("Feature hashtags…")
                            Accessible.name: qsTr("Featured hashtags")
                            flat: true
                            font.pointSize: Theme.caption
                            onClicked: session.pages.open("featured-tags")
                        }
                    }

                    // G59 — on your own profile, the people you feature.
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s3
                        visible: root.profile.isSelf && root.profile.endorsed.length > 0
                        spacing: Theme.s1
                        Text {
                            text: qsTr("People you feature")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                            font.bold: true
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.s2
                            Repeater {
                                model: root.profile.endorsed
                                delegate: Avatar {
                                    id: featured
                                    required property var modelData
                                    initials: featured.modelData.initials
                                    hue: featured.modelData.hue
                                    source: featured.modelData.avatarUrl
                                    size: 32
                                    Accessible.role: Accessible.Button
                                    Accessible.name: featured.modelData.name
                                    HoverHandler { id: featuredHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler {
                                        onTapped: root.profile.openAccount(featured.modelData.accountId)
                                    }
                                    KeyboardPress { onPressed: root.profile.openAccount(featured.modelData.accountId) }
                                    ToolTip.visible: featuredHover.hovered
                                    ToolTip.text: Theme.plain(featured.modelData.name)
                                }
                            }
                        }
                    }

                    ProfileCollections {
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s3
                        accountId: root.profile.accountId
                    }

                    // G61 — the web app's tabs.
                    TabBar {
                        id: tabs
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.s3
                        Accessible.name: qsTr("Which of their posts to show")
                        currentIndex: Math.max(0, root.profile.tabs.findIndex(
                                                   (t) => t.value === root.profile.tab))
                        Repeater {
                            model: root.profile.tabs
                            delegate: TabButton {
                                id: tabButton
                                required property var modelData
                                text: tabButton.modelData.title
                                onClicked: root.profile.tab = tabButton.modelData.value
                            }
                        }
                    }

                    // Posts: boosts in or out, and the hashtag it is narrowed to.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s1
                        visible: root.profile.tab === 0
                        spacing: Theme.s2
                        Button {
                            visible: root.profile.tagFilter.length > 0
                            flat: true
                            text: Theme.plain("#" + root.profile.tagFilter + "  ✕")
                            font.pointSize: Theme.caption
                            onClicked: root.profile.tagFilter = ""
                            Accessible.name: qsTr("Showing posts tagged %1. Show all posts")
                                                 .arg(root.profile.tagFilter)
                        }
                        Item { Layout.fillWidth: true }
                        CheckBox {
                            text: qsTr("Boosts")
                            font.pointSize: Theme.caption
                            enabled: root.profile.tagFilter.length === 0
                            checked: root.profile.showBoosts
                            onToggled: root.profile.showBoosts = checked
                            ToolTip.visible: hovered
                            ToolTip.delay: 800
                            ToolTip.text: qsTr("Shows or hides the posts this account boosted.")
                        }
                    }
                    // G57 — your drafts, what waits to be sent, and what is
                    // scheduled.
                    DraftsList {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 420
                        Layout.leftMargin: Theme.s3
                        Layout.rightMargin: Theme.s3
                        Layout.topMargin: Theme.s2
                        visible: root.profile.tab === 5
                    }
                    // Saved: favourites or bookmarks.
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: Theme.s2
                        visible: root.profile.tab === 4
                        spacing: 0
                        Accessible.name: qsTr("Which saved posts to show")
                        Button {
                            text: qsTr("Favourites")
                            checkable: true
                            checked: root.profile.savedKind === "favourites"
                            flat: root.profile.savedKind !== "favourites"
                            onClicked: root.profile.savedKind = "favourites"
                        }
                        Button {
                            text: qsTr("Bookmarks")
                            checkable: true
                            checked: root.profile.savedKind === "bookmarks"
                            flat: root.profile.savedKind !== "bookmarks"
                            onClicked: root.profile.savedKind = "bookmarks"
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.s4
                        Layout.rightMargin: Theme.s4
                        Layout.topMargin: Theme.s1
                        Layout.bottomMargin: Theme.s1
                        visible: root.profile.tab === 4 && root.profile.savedKind === "bookmarks"
                        horizontalAlignment: Text.AlignHCenter
                        // 05 §10 — a bookmark is private and a favourite is
                        // not, and people conflate them.
                        text: qsTr("Private to you.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.s1
                        implicitHeight: 1
                        color: Theme.separator
                    }
                }

                delegate: StatusRow {
                    onOpenRequested: (id) => root.openStatus(id)
                    onMediaRequested: (a, i, who) => root.openMedia(a, i, who)
                }

                // 05 §11 — three designed states, not a spinner.
                footer: Item {
                    width: list.width
                    // Under posts too, where it says why there are no more.
                    visible: list.count === 0 || root.profile.error.length > 0
                    height: visible ? footerText.implicitHeight + Theme.s6 * 3 : 0
                    Text {
                        textFormat: Text.PlainText
                        id: footerText
                        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: Theme.s6 }
                        horizontalAlignment: Text.AlignHCenter
                        text: root.profile.loading ? qsTr("Loading…")
                            : root.profile.error.length > 0 ? root.profile.error
                            : qsTr("Nothing here yet")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    // -- Followers / following, pushed over the profile. --------------------
    ColumnLayout {
        anchors.fill: parent
        visible: root.profile.peopleOpen
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.headerHeight
            color: Theme.background
            HeaderBarArea { anchors.fill: parent }
            RowLayout {
                anchors { fill: parent; leftMargin: Theme.s3 + root.leadingInset
                          rightMargin: Theme.s3 + root.trailingInset }
                spacing: Theme.s2
                ToolButton {
                    text: "‹"
                    contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                    onClicked: root.profile.closePeople()
                    Accessible.name: qsTr("Back to profile")
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: root.profile.peopleTitle
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    font.bold: true
                    elide: Text.ElideRight
                }
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
        }

        ListView {
            id: peopleList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.profile.people
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            onContentYChanged: {
                if (count > 0
                    && indexAt(contentX, contentY + height) >= count - 5) {
                    root.profile.people.loadMore()
                }
            }

            delegate: AccountRow {
                width: peopleList.width
                onOpenRequested: (id) => root.profile.openAccount(id)
                onFollowToggled: (row) => root.profile.people.toggleFollow(row)
            }

            Text {
                anchors.centerIn: parent
                visible: peopleList.count === 0 && !root.profile.people.loading
                textFormat: Text.PlainText
                text: root.profile.people.error.length > 0
                      ? root.profile.people.error
                      : qsTr("Nobody here.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.footnote
            }
        }
    }

    Dialog {
        id: unfollowConfirm
        anchors.centerIn: parent
        width: 360
        modal: true
        title: qsTr("Unfollow %1?").arg(Theme.plain(root.profile.displayName))
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Unfollow")
        onAccepted: root.profile.toggleFollow()
        Text {
            width: unfollowConfirm.availableWidth
            text: qsTr("Their posts will stop appearing in My Feed.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    // G60 — the private note: seen by nobody else, emptied to remove it.
    Dialog {
        id: noteDialog
        anchors.centerIn: parent
        width: 360
        modal: true
        title: qsTr("Your private note")
        standardButtons: Dialog.Cancel | Dialog.Save
        onAboutToShow: noteField.text = root.profile.note
        onOpened: noteField.forceActiveFocus()
        onAccepted: root.profile.setNote(noteField.text)
        ColumnLayout {
            width: noteDialog.availableWidth
            spacing: Theme.s2
            TextArea {
                verticalAlignment: TextEdit.AlignTop
                id: noteField
                Layout.fillWidth: true
                Layout.preferredHeight: 96
                wrapMode: TextEdit.Wrap
                placeholderText: qsTr("Only you ever see this.")
                Accessible.name: qsTr("Your private note")
                background: Rectangle {
                    color: Theme.background
                    border.color: Theme.separator
                    border.width: 1
                    radius: 2
                }
            }
        }
    }

    Dialog {
        id: removeFollowerConfirm
        anchors.centerIn: parent
        width: 360
        modal: true
        title: qsTr("Remove this follower?")
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Remove from followers")
        onAccepted: root.profile.removeFromFollowers()
        Text {
            width: removeFollowerConfirm.availableWidth
            text: qsTr("They are not told, and can follow you again.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }

    Dialog {
        id: blockServerConfirm
        anchors.centerIn: parent
        width: 360
        modal: true
        title: qsTr("Block everyone on %1?").arg(Theme.plain(root.profile.remoteHost))
        standardButtons: Dialog.Cancel | Dialog.Ok
        Component.onCompleted: standardButton(Dialog.Ok).text = qsTr("Block server")
        onAccepted: root.profile.blockDomain()
        Text {
            width: blockServerConfirm.availableWidth
            text: qsTr("You will not see posts from that server, and its people cannot "
                       + "follow you.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
    }
}
