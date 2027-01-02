// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// 05 §5 — ancestors above, the focused status raised in the middle,
// descendants below as an indented tree with a thread line.
//
// G30 — every entry is the same StatusRow every list draws, so a post in the
// thread can be liked, boosted, bookmarked, replied to, translated, voted
// in, opened and acted on from its menu, with the reader's content-warning
// and sensitive-media settings; the post the thread is about carries its
// details and a reply field.
Item {
    id: root
    /// GNOME: room for the window buttons at the header's end.
    property int trailingInset: 0
    /// Room for them at its start, where no sidebar is beside it.
    property int leadingInset: 0
    /// Pushed over the content: the way back stands at the start.
    property bool showsBack: false
    signal backRequested()
    function focusList() { list.forceActiveFocus() }

    /// The session's thread, or (G09) a window's own.
    property var thread: threadModel
    /// G09 — in a window of its own: closing closes the window, and a post
    /// opened from it opens in the same window.
    property bool inWindow: false
    signal closeRequested()
    /// In a window: load the thread again.
    signal retryRequested()
    function retry() { if (root.inWindow) root.retryRequested(); else root.app.retryThread() }
    readonly property var app: session
    signal mediaRequested(var attachments, int index, string author)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.headerHeight
            color: Theme.background
            // On GNOME the header is the title bar and is always there.
            // A pending or failed request must remain dismissible on wide
            // non-GNOME windows, even before the first post arrives.
            visible: root.thread.count > 0 || root.thread.loading || root.thread.error.length > 0
                     || Theme.headerBar || root.showsBack
            HeaderBarArea { anchors.fill: parent }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 1
                color: Theme.separator
            }
            RowLayout {
                anchors { fill: parent; leftMargin: Theme.s3 + root.leadingInset
                          rightMargin: Theme.s3 + root.trailingInset }
                ToolButton {
                    visible: root.showsBack
                    text: "‹"
                    contentItem: Icon { name: "back"; fallback: "‹"; size: 16; color: Theme.label }
                    onClicked: root.backRequested()
                    Accessible.name: qsTr("Back")
                    ToolTip.visible: hovered
                    ToolTip.delay: 800
                    ToolTip.text: qsTr("Back")
                }
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: root.thread.loading ? qsTr("Loading thread…")
                                              : qsTr("Thread")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                // G100, G39 — the whole thread in your language; as one article.
                component HeaderLink: Text {
                    id: link
                    signal activated()
                    textFormat: Text.PlainText
                    color: Theme.accent
                    font.pointSize: Theme.caption
                    font.underline: linkHover.hovered
                    Accessible.role: Accessible.Link
                    Accessible.name: link.text
                    HoverHandler { id: linkHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: link.activated() }
                    KeyboardPress { onPressed: link.activated() }
                }
                property bool threadTranslated: false
                HeaderLink {
                    visible: !root.inWindow && root.app.translationAvailable && root.thread.count > 1 && !root.thread.loading
                    text: parent.threadTranslated ? qsTr("Show originals") : qsTr("Translate thread")
                    onActivated: {
                        if (parent.threadTranslated) { root.app.showThreadOriginals(); parent.threadTranslated = false }
                        else if (root.app.translateThread() > 0) parent.threadTranslated = true
                        else root.app.toast(qsTr("Everything here is in your language already."))
                    }
                }
                // G99 — a summary from the Nextcloud Assistant, when asked.
                HeaderLink {
                    visible: !root.inWindow && root.thread.count > 2 && !root.thread.loading
                             && session.nextcloud.assistantCan("core:text2text:summary")
                    text: summary.pending > 0 ? qsTr("Summarizing…") : qsTr("Summarize")
                    onActivated: if (summary.pending === 0)
                        summary.pending = session.nextcloud.runAssistant("core:text2text:summary",
                                                                         root.app.threadPlainText())
                }
                HeaderLink {
                    visible: !root.inWindow && root.thread.count > 1 && !root.thread.loading
                    text: qsTr("Read as article")
                    onActivated: root.app.readThreadAsArticle()
                }
                Icon {
                    visible: !root.showsBack
                    name: "close"
                    fallback: "✕"
                    size: 14
                    color: Theme.tertiaryLabel
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close thread")
                    TapHandler { onTapped: root.inWindow ? root.closeRequested() : root.app.closeThread() }
                    KeyboardPress { outset: 4; onPressed: root.inWindow ? root.closeRequested() : root.app.closeThread() }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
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
            model: root.thread
            reuseItems: true
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            // 05 §5 — the focused status scrolls to a stable position on
            // open, with ancestors already laid out above it, so it does not
            // jump once they arrive. Opening a fold, later, moves nothing.
            onCountChanged: {
                if (list.count > 0 && root.thread.loading) {
                    list.positionViewAtIndex(root.thread.focusedRow, ListView.Contain)
                }
            }

            delegate: StatusRow {
                id: entry
                required property int indent
                required property bool isFocused
                required property var folds

                threadIndent: entry.indent
                focusedPost: entry.isFocused
                showsContext: false
                threadFolds: entry.folds
                onOpenRequested: (id) => {
                    if (id !== root.thread.focusedStatusId) {
                        if (root.inWindow) root.app.loadThreadInto(root.thread, id)
                        else root.app.openThread(id)
                    }
                }
                onMediaRequested: (a, i, who) => root.mediaRequested(a, i, who)
                onFoldRequested: (key) => root.thread.expandFold(key)
            }

            // The post was known; what was said around it could not be read.
            footer: ListState {
                width: list.width
                visible: list.count > 0 && failed
                height: visible ? implicitHeight + Theme.s3 : 0
                error: root.thread.error
                onRetry: root.retry()
            }
        }
    }

    // 05 §11 — every list has three non-default states and each is designed.
    ListState {
        anchors.centerIn: parent
        width: parent.width - Theme.s6
        visible: root.thread.count === 0
        loading: root.thread.loading
        error: root.thread.error
        busy: qsTr("Loading thread…")
        empty: qsTr("Select a post to see the thread")
        onRetry: root.retry()
    }

    Popup {
        id: summary
        property int pending: 0
        property string text: ""
        anchors.centerIn: Overlay.overlay
        width: Math.min(460, root.width - Theme.s5)
        padding: Theme.s4
        Connections {
            target: session.nextcloud
            function onAssistantFinished(request, ok, text, error) {
                if (request !== summary.pending) return
                summary.pending = 0
                if (ok) { summary.text = text; summary.open() }
                else root.app.toast(error)
            }
        }
        ColumnLayout {
            width: parent.width
            spacing: Theme.s2
            Text { text: qsTr("Summary"); color: Theme.label; font.pointSize: Theme.headline; font.weight: Font.DemiBold }
            Text { Layout.fillWidth: true; text: summary.text; wrapMode: Text.Wrap; color: Theme.label
                   font.pointSize: Theme.body; textFormat: Text.PlainText }
            Text { Layout.fillWidth: true; text: qsTr("Written by your Nextcloud Assistant — it can be wrong.")
                   color: Theme.secondaryLabel; font.pointSize: Theme.caption; wrapMode: Text.Wrap }
        }
    }
}
