// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A new account's first steps: hashtags, people, the way over from another
// network. Two or three small pages, each one skippable, the whole of it
// closable at any time and then not shown to this account again. Also
// reached later from an empty My Feed.
Dialog {
    id: root

    /// session.gettingStarted.
    property var guide: null
    /// The account being set up, for people who have several.
    property string handle: ""
    property int page: 0
    property string accountId: ""
    readonly property var steps: root.guide ? root.guide.steps : []
    readonly property bool loading: root.guide !== null && root.guide.loading
    readonly property string step: root.loading ? "" : root.steps.length === 0 ? "none"
                                 : root.steps[Math.min(root.page, root.steps.length - 1)]
    readonly property bool last: root.page >= root.steps.length - 1

    signal lookAroundRequested()
    signal moveInRequested()
    signal blueskyRequested()

    function start() {
        if (root.opened || !root.guide) return
        root.page = 0
        root.accountId = root.guide.accountId
        root.guide.load()
        root.open()
    }

    Connections {
        target: root.guide
        function onOffered() { root.start() }
        // Another account came to the front: these steps are not its own.
        function onAccountChanged() { root.close() }
    }

    modal: true
    title: root.step === "interests" ? qsTr("What are you into?")
         : root.step === "people" ? qsTr("People to follow")
         : root.step === "bringFollows" ? qsTr("Bring your people")
         : root.step === "none" ? qsTr("Find people to follow")
         : qsTr("Get started")
    width: Math.min(480, parent ? parent.width - Theme.s6 : 480)
    height: Math.min(600, parent ? parent.height - Theme.s6 : 600)
    closePolicy: Popup.CloseOnEscape
    onClosed: if (root.guide) root.guide.settle(root.accountId)
    onPageChanged: scroll.contentY = 0

    component Hint: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }
    component SectionTitle: Text {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s2
        textFormat: Text.PlainText
        color: Theme.label
        font.pointSize: Theme.footnote
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }

    contentItem: Flickable {
        id: scroll
        contentWidth: width
        contentHeight: pages.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: pages
            width: scroll.width - Theme.s2
            spacing: Theme.s3

            Text {
                Layout.fillWidth: true
                visible: root.handle.length > 0
                text: "@" + root.handle
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }

            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: Theme.s6
                visible: root.loading
                running: root.loading
                Accessible.name: qsTr("Loading")
            }

            // -- What are you into? ----------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.step === "interests"
                spacing: Theme.s3
                Hint { text: qsTr("Follow a few hashtags, and posts that use them show up in My Feed.") }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Repeater {
                        model: root.guide ? root.guide.tags : []
                        delegate: AbstractButton {
                            id: chip
                            required property var modelData
                            readonly property bool followed: chip.modelData.followed
                            leftPadding: Theme.s3
                            rightPadding: Theme.s3
                            topPadding: Theme.s1 + 1
                            bottomPadding: Theme.s1 + 1
                            text: Theme.plain("#" + chip.modelData.name)
                            checkable: true
                            checked: chip.followed
                            Accessible.role: Accessible.CheckBox
                            Accessible.name: chip.text
                            Accessible.checked: chip.followed
                            onClicked: root.guide.toggleTag(chip.modelData.name)
                            background: Rectangle {
                                radius: height / 2
                                color: chip.followed ? Theme.accentMuted
                                     : chip.hovered ? Theme.surfaceRaised : Theme.surface
                                border.width: chip.visualFocus ? 2 : 1
                                border.color: chip.visualFocus || chip.followed ? Theme.accent : Theme.separator
                            }
                            contentItem: Text {
                                text: (chip.followed ? "✓ " : "") + chip.text
                                textFormat: Text.PlainText
                                color: Theme.label
                                font.pointSize: Theme.footnote
                            }
                        }
                    }
                }
            }

            // -- People ----------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.step === "people"
                spacing: Theme.s2
                SectionTitle {
                    visible: packRows.count > 0
                    text: qsTr("Starter packs")
                }
                Repeater {
                    id: packRows
                    model: root.guide ? root.guide.packs : []
                    delegate: RowLayout {
                        id: pack
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.s3
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text {
                                Layout.fillWidth: true
                                text: pack.modelData.name
                                textFormat: Text.PlainText
                                color: Theme.label
                                font.pointSize: Theme.footnote
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: pack.modelData.detail.length > 0 ? pack.modelData.detail
                                    : qsTr("%n people", "", pack.modelData.size)
                                textFormat: Text.PlainText
                                color: Theme.tertiaryLabel
                                font.pointSize: Theme.caption
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                        }
                        Button {
                            enabled: pack.modelData.state === ""
                            text: pack.modelData.state === "done" ? qsTr("Following")
                                : pack.modelData.state === "busy" ? qsTr("Following…")
                                : qsTr("Follow all")
                            Accessible.name: text + " — " + pack.modelData.name
                            onClicked: root.guide.followPack(pack.modelData.slug)
                        }
                    }
                }
                SectionTitle {
                    visible: packRows.count > 0 && peopleRows.count > 0
                    text: qsTr("Suggestions")
                }
                Hint {
                    visible: peopleRows.count > 0
                    text: qsTr("Suggested by your server. You can unfollow anyone later.")
                }
                Repeater {
                    id: peopleRows
                    model: root.guide ? root.guide.people : null
                    delegate: AccountRow {
                        Layout.fillWidth: true
                        onFollowToggled: (row) => root.guide.people.toggleFollow(row)
                    }
                }
            }

            // -- Bring your people -----------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.step === "bringFollows"
                spacing: Theme.s3
                Hint { text: qsTr("Already on Instagram, Bluesky or another server? Follow the same people here.") }
                Button {
                    Layout.fillWidth: true
                    text: qsTr("From another account or Instagram")
                    onClicked: { root.close(); root.moveInRequested() }
                }
                Button {
                    Layout.fillWidth: true
                    text: qsTr("From Bluesky")
                    onClicked: { root.close(); root.blueskyRequested() }
                }
            }

            // -- A server with nothing to offer ----------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.step === "none"
                spacing: Theme.s3
                Hint { text: qsTr("Your server has no suggestions yet. Search for people you know, or look around.") }
                Button {
                    text: qsTr("Look around")
                    onClicked: { root.close(); root.lookAroundRequested() }
                }
            }
        }
    }

    footer: Item {
        implicitHeight: buttons.implicitHeight + Theme.s3 * 2
        RowLayout {
            id: buttons
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                      leftMargin: Theme.s4; rightMargin: Theme.s4 }
            spacing: Theme.s2
            Button {
                visible: root.page === 0 && !root.last
                flat: true
                text: qsTr("Skip")
                onClicked: root.close()
            }
            Button {
                visible: root.page > 0
                flat: true
                text: qsTr("Back")
                onClicked: root.page -= 1
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.steps.length > 1 && !root.loading
                      ? qsTr("Step %1 of %2").arg(root.page + 1).arg(root.steps.length) : ""
                textFormat: Text.PlainText
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
            }
            Button {
                enabled: !root.loading
                highlighted: true
                text: root.last ? qsTr("Done") : qsTr("Continue")
                onClicked: { if (root.last) root.close(); else root.page += 1 }
            }
        }
    }
}
