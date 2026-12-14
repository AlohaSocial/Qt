// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §4 — the row. Static structure; every conditional part is a Loader with
// `active` bound, never a Component recreated per change. No JavaScript in a
// binding path: every formatted value arrives as a model role.
Item {
    id: root

    required property int index
    required property string statusId
    required property string authorName
    required property string handle
    required property string avatarInitials
    required property int    avatarHue
    required property string avatarUrl
    required property string timeAgo
    required property string contentStyled
    required property string contentPlain
    required property string spoilerText
    required property bool   hasContentWarning
    required property string boostedBy
    required property string repliesCount
    required property string reblogsCount
    required property string favouritesCount
    required property bool   favourited
    required property bool   reblogged
    required property bool   bookmarked
    required property int    attachmentCount
    required property string attachmentAlt
    required property string attachmentUrl
    required property string attachmentBlurHash
    required property real   attachmentAspect
    required property bool   attachmentIsVideo
    required property var    attachments
    required property string contentKind
    required property bool   sensitive
    required property string accountId
    required property string statusUrl
    required property string language
    required property var    poll
    required property string translationAttribution

    signal favouriteToggled(int row)
    signal reblogToggled(int row)
    signal bookmarkToggled(int row)
    signal linkActivated(string href, string kind)
    signal reportRequested(int row)
    signal profileRequested(string accountId)
    signal translateRequested(string statusId)
    signal undoTranslationRequested(string statusId)
    signal pollVoteRequested(string pollId, var choices)
    signal openRequested(string id)
    signal replyRequested(int row)
    signal mediaRequested(var attachments, int index, string author)

    // Per-status, remembered for the session only — 05 §4.
    property bool cwExpanded: false

    implicitHeight: layout.implicitHeight + Theme.s4 * 2
    width: ListView.view ? ListView.view.width : 600

    // One accessibility element for the whole row, as 12 §3 requires: the
    // action row is exposed through named actions, not six focusable children.
    Accessible.role: Accessible.ListItem
    Accessible.name: root.authorName + ", " + root.timeAgo + ", " + root.contentPlain

    Rectangle {
        anchors.fill: parent
        color: hover.hovered ? Theme.surface : "transparent"
        Behavior on color { enabled: !Theme.reduceMotion
                            ColorAnimation { duration: Theme.fast } }
    }
    HoverHandler { id: hover }

    // 05 §4 — clicking the row opens the thread. The action row and links
    // take their clicks first, so this only fires on the body.
    TapHandler {
        onTapped: root.openRequested(root.statusId)
        gesturePolicy: TapHandler.ReleaseWithinBounds
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.separator
    }

    ColumnLayout {
        id: layout
        anchors {
            fill: parent
            margins: Theme.s4
        }
        spacing: Theme.s2

        // Context line: boost attribution, reply attribution, pin markers.
        // One line, never two.
        RowLayout {
            Layout.fillWidth: true
            visible: root.boostedBy.length > 0
            spacing: Theme.s2
            Text {
                text: "↻"
                color: Theme.boost
                font.pointSize: Theme.caption
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Boosted by %1").arg(root.boostedBy)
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
                        text: root.authorName
                        color: Theme.label
                        font.pointSize: Theme.body
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.maximumWidth: 240
                    }
                    Text {
                        text: root.handle
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        text: root.timeAgo
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.footnote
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
                                text: root.spoilerText
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                wrapMode: Text.Wrap
                            }
                            Text {
                                text: root.cwExpanded ? qsTr("Hide") : qsTr("Show")
                                color: Theme.accent
                                font.pointSize: Theme.caption
                                font.bold: true
                                TapHandler { onTapped: root.cwExpanded = !root.cwExpanded }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                            }
                        }
                    }
                }

                // 01 §3 — Text.StyledText, never Text.RichText: the latter is
                // QTextDocument-backed and far too slow for a scrolling list.
                Text {
                    Layout.fillWidth: true
                    visible: !root.hasContentWarning || root.cwExpanded
                    text: root.contentStyled
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    color: Theme.label
                    font.pointSize: Theme.body
                    lineHeight: 1.25
                    onLinkActivated: (href) => {
                        // 05 §5 — the parser resolved this at parse time;
                        // nothing is re-parsed here.
                        const target = timelineModel.linkTargetAt(root.index, href)
                        root.linkActivated(
                            target.kind === "mention" ? target.acct
                          : target.kind === "hashtag" ? target.tag
                                                      : target.url,
                            target.kind)
                    }
                    linkColor: Theme.accent
                    HoverHandler {
                        cursorShape: parent.hoveredLink.length > 0
                                     ? Qt.PointingHandCursor : Qt.ArrowCursor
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
                        text: root.translationAttribution
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        font.italic: true
                    }
                    Text {
                        text: qsTr("Show original")
                        color: Theme.accent
                        font.pointSize: Theme.caption
                        TapHandler {
                            onTapped: root.undoTranslationRequested(root.statusId)
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                    Item { Layout.fillWidth: true }
                }

                // 05 §4 — the poll, where there is one.
                PollView {
                    Layout.fillWidth: true
                    visible: root.poll !== undefined && root.poll !== null
                             && (!root.hasContentWarning || root.cwExpanded)
                    poll: root.poll
                    onVote: (pollId, choices) =>
                        root.pollVoteRequested(pollId, choices)
                }

                // 05 §4 — sensitive media obeys the reading policy: `default`
                // blurs it with the blurhash and one click reveals. The
                // placeholder is the same blurhash either way, so revealing
                // costs no layout.
                Loader {
                    Layout.fillWidth: true
                    active: root.attachmentCount > 0
                            && (!root.hasContentWarning || root.cwExpanded)
                    visible: active
                    sourceComponent: Item {
                        implicitHeight: Math.min(
                            420, width / Math.max(0.3, root.attachmentAspect))

                        RemoteImage {
                            id: media
                            anchors.fill: parent
                            source: root.sensitive && !revealed
                                    ? "" : root.attachmentUrl
                            blurHash: root.attachmentBlurHash
                            aspect: root.attachmentAspect
                        }

                        property bool revealed: false

                        // A video still carries a play affordance; playback
                        // itself is Video and Shorts mode's business.
                        Rectangle {
                            anchors.centerIn: parent
                            visible: root.attachmentIsVideo && parent.revealed
                            width: 54; height: 54; radius: 27
                            color: Qt.rgba(0, 0, 0, 0.5)
                            Text {
                                anchors.centerIn: parent
                                text: "\u25b6"
                                color: "white"
                                font.pointSize: Theme.title3
                            }
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            visible: root.sensitive && !parent.revealed
                            width: reveal.implicitWidth + Theme.s4
                            height: reveal.implicitHeight + Theme.s2
                            radius: 14
                            color: Qt.rgba(0, 0, 0, 0.6)
                            Text {
                                id: reveal
                                anchors.centerIn: parent
                                text: qsTr("Sensitive \u2014 click to show")
                                color: "white"
                                font.pointSize: Theme.caption
                            }
                        }

                        TapHandler {
                            onTapped: {
                                // A sensitive post needs one click to reveal
                                // and another to open: revealing is consent,
                                // not a request to see it full screen.
                                if (root.sensitive && !parent.revealed) {
                                    parent.revealed = true
                                } else {
                                    root.mediaRequested(root.attachments, 0,
                                                        root.authorName)
                                }
                            }
                        }

                        // 06 §8 — an ALT badge only where a description
                        // exists. Never a fake one.
                        Rectangle {
                            anchors { left: parent.left; bottom: parent.bottom
                                      margins: Theme.s2 }
                            visible: root.attachmentAlt.length > 0
                            width: altText.implicitWidth + Theme.s2
                            height: altText.implicitHeight + 4
                            radius: 4
                            color: Qt.rgba(0, 0, 0, 0.6)
                            Text {
                                id: altText
                                anchors.centerIn: parent
                                text: qsTr("ALT")
                                color: "white"
                                font.pointSize: Theme.caption
                                font.bold: true
                            }
                        }

                        Rectangle {
                            anchors { right: parent.right; bottom: parent.bottom
                                      margins: Theme.s2 }
                            visible: root.attachmentCount > 1
                            width: moreText.implicitWidth + Theme.s2
                            height: moreText.implicitHeight + 4
                            radius: 4
                            color: Qt.rgba(0, 0, 0, 0.6)
                            Text {
                                id: moreText
                                anchors.centerIn: parent
                                text: "+" + (root.attachmentCount - 1)
                                color: "white"
                                font.pointSize: Theme.caption
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s4
                    Accessible.role: Accessible.Grouping

                    ActionButton {
                        glyph: "↩"; count: root.repliesCount
                        description: qsTr("Reply")
                        // The signal was declared and never emitted: the
                        // reply button did nothing.
                        onTriggered: root.replyRequested(root.index)
                    }
                    ActionButton {
                        glyph: "↻"; count: root.reblogsCount
                        active: root.reblogged; activeColor: Theme.boost
                        description: qsTr("Boost")
                        onTriggered: root.reblogToggled(root.index)
                    }
                    ActionButton {
                        glyph: "★"; count: root.favouritesCount
                        active: root.favourited; activeColor: Theme.favourite
                        description: qsTr("Favourite")
                        onTriggered: root.favouriteToggled(root.index)
                    }
                    ActionButton {
                        glyph: "⚑"
                        active: root.bookmarked; activeColor: Theme.bookmark
                        description: qsTr("Bookmark")
                        onTriggered: root.bookmarkToggled(root.index)
                    }
                    Item { Layout.fillWidth: true }

                    // 05 §4 — everything that is not one of the four primary
                    // actions lives here rather than crowding the row.
                    ActionButton {
                        glyph: "⋯"
                        description: qsTr("More actions")
                        onTriggered: overflow.popup()
                    }

                    Menu {
                        id: overflow
                        MenuItem {
                            text: qsTr("Open profile")
                            onTriggered: root.profileRequested(root.accountId)
                        }
                        MenuItem {
                            text: qsTr("Copy link to post")
                            // A status with no url is one this server has not
                            // published a permalink for; there is nothing to
                            // copy and the item says so by being absent.
                            visible: root.statusUrl.length > 0
                            height: visible ? implicitHeight : 0
                            onTriggered: mediaActions.copyLink(root.statusUrl)
                        }
                        MenuSeparator {}
                        MenuItem {
                            // 10 §4 — the action exists only where the server
                            // can actually translate this post's language
                            // into one the reader reads. Absent, not disabled.
                            text: qsTr("Translate")
                            visible: session.translationAvailable
                                     && root.translationAttribution.length === 0
                                     && root.language.length > 0
                            height: visible ? implicitHeight : 0
                            onTriggered: root.translateRequested(root.statusId)
                        }
                        MenuItem {
                            text: qsTr("Show original")
                            visible: root.translationAttribution.length > 0
                            height: visible ? implicitHeight : 0
                            onTriggered: root.undoTranslationRequested(root.statusId)
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: qsTr("Report…")
                            enabled: session.signedIn
                            onTriggered: root.reportRequested(root.index)
                        }
                    }
                }
            }
        }
    }
}
