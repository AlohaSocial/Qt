// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G06, 03 §10 — the sign-in screen: the server field (a handle works too),
// the server's card with its rules once found, what was tried when nothing
// answered, and the API address behind Advanced. The content area when
// nothing is signed in; the body of the sign-in dialog for another account
// (G04) or an expired one.
Item {
    id: root

    /// session.signInFlow.
    property var flow: null
    /// session.pledge — asked before the first look at any server (G95).
    property var pledge: null
    /// Offer reading the server without an account (the first sign-in only).
    property bool offersGuest: false
    signal lookAroundRequested()
    /// The dialog this sits in closes.
    signal cancelRequested()

    readonly property int phase: root.flow ? root.flow.phase : 0
    // SignInController.Phase.
    readonly property bool idle: root.phase === 0
    readonly property bool probing: root.phase === 1
    readonly property bool found: root.phase === 2
    readonly property bool authorising: root.phase === 3
    readonly property bool failed: root.phase === 4
    readonly property string purpose: root.flow ? root.flow.purpose : "first"
    property bool copied: false
    property string pending: ""

    implicitWidth: 440
    implicitHeight: column.implicitHeight + Theme.s5 * 2

    /// Runs `action` once "Before you start" is agreed to.
    function afterPledge(action) {
        if (root.pledge && !root.pledge.accepted && root.purpose !== "again") {
            root.pending = action
            pledgeDialog.open()
            return
        }
        root.run(action)
    }
    function run(action) {
        if (action === "probe") {
            root.copied = false
            root.flow.probe(field.text)
        } else if (action === "look") {
            root.lookAroundRequested()
        } else if (action === "manual") {
            root.flow.useManualBase(manualField.text)
        } else if (action === "authorise") {
            root.flow.authorise()
        }
    }
    function focusField() { field.forceActiveFocus() }

    SafetyPledgeDialog {
        id: pledgeDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        pledge: root.pledge
        onAgreed: root.run(root.pending)
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            id: column
            x: Math.max(Theme.s5, (parent.width - width) / 2)
            y: Theme.s5
            width: Math.min(440, root.width - Theme.s5 * 2)
            spacing: Theme.s3

            // -- Whose sign-in, when it renews one ---------------------------
            Text {
                Layout.fillWidth: true
                text: root.purpose === "again" ? qsTr("Sign in again")
                    : root.purpose === "add" ? qsTr("Add account")
                    : qsTr("Aloha Social")
                color: Theme.label
                font.pointSize: Theme.title3
                font.bold: true
                Accessible.role: Accessible.Heading
            }
            Text {
                Layout.fillWidth: true
                visible: root.purpose === "first"
                text: qsTr("Text, photos, video and shorts from across the fediverse, in one app.")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.purpose === "again" && root.flow !== null
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: root.flow ? qsTr("Sign in as %1 to pick up where you left off.")
                                          .arg(root.flow.againHandle) : ""
                    color: Theme.label
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Your posts, drafts and settings are still here.")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
            }

            // -- The server field ------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.s2
                visible: root.idle || root.failed
                spacing: Theme.s2
                Text {
                    text: qsTr("Your server")
                    color: Theme.label
                    font.pointSize: Theme.caption
                    font.bold: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    TextField {
                        id: field
                        Layout.fillWidth: true
                        placeholderText: qsTr("cloud.example.com or @you@cloud.example.com")
                        selectByMouse: true
                        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                        Accessible.name: qsTr("Your server")
                        onAccepted: if (continueButton.enabled) root.afterPledge("probe")
                    }
                    Button {
                        id: continueButton
                        text: qsTr("Continue")
                        enabled: root.flow !== null && root.flow.isValidAddress(field.text)
                        onClicked: root.afterPledge("probe")
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: field.text.trim().length > 0 && !continueButton.enabled
                    text: qsTr("That doesn't look like a server address. Try "
                               + "cloud.example.com or @you@cloud.example.com.")
                    color: Theme.destructive
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.idle
                    text: qsTr("Aloha Social works with Nextcloud, Mastodon, and any server "
                               + "that speaks the Mastodon API.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                Text {
                    visible: root.idle
                    text: "<a href=\"https://nextcloud.com\">" + qsTr("What is Nextcloud?") + "</a>"
                    textFormat: Text.StyledText
                    linkColor: Theme.accent
                    font.pointSize: Theme.caption
                    onLinkActivated: (link) => session.openContentLink(link)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }

            // -- Probing -----------------------------------------------------
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.s2
                visible: root.probing
                spacing: Theme.s3
                BusyIndicator {
                    running: root.probing
                    implicitWidth: 22
                    implicitHeight: 22
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("Looking for the API…")
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: root.flow ? root.flow.candidate : ""
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        elide: Text.ElideMiddle
                    }
                }
            }

            // -- Found: the server's card ------------------------------------
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: Theme.s2
                visible: root.found || root.authorising
                implicitHeight: card.implicitHeight + Theme.s3 * 2
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.separator
                border.width: 1
                RowLayout {
                    id: card
                    anchors { fill: parent; margins: Theme.s3 }
                    spacing: Theme.s3
                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: 48
                        implicitHeight: 48
                        radius: 10
                        color: Theme.accentMuted
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: root.flow ? root.flow.thumbnailUrl : ""
                            visible: status === Image.Ready
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            text: root.flow ? root.flow.serverTitle : ""
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: root.flow ? root.flow.serverDomain : ""
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: root.flow ? root.flow.serverDescription : ""
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.caption
                            wrapMode: Text.Wrap
                            maximumLineCount: 4
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: root.flow ? root.flow.serverFacts : ""
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: (root.found || root.authorising) && root.flow !== null
                         && root.flow.rules.length > 0
                spacing: Theme.s1
                Text {
                    text: qsTr("Server rules")
                    color: Theme.label
                    font.pointSize: Theme.caption
                    font.bold: true
                }
                Repeater {
                    model: root.flow ? root.flow.rules : []
                    delegate: Text {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        text: (index + 1) + ". " + modelData.text
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: root.found
                spacing: Theme.s2
                Button {
                    Layout.fillWidth: true
                    text: qsTr("Sign in")
                            onClicked: root.afterPledge("authorise")
                }
                // 03 §10 — a window losing focus to a browser is startling
                // when unannounced.
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Your browser opens so you can approve the sign-in on your server.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: root.flow ? root.flow.errorMessage : ""
                    color: Theme.destructive
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Button {
                        flat: true
                        text: qsTr("Use a different server")
                        onClicked: { root.flow.reset(); field.forceActiveFocus() }
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        flat: true
                        visible: root.flow !== null && root.flow.createAccountUrl.length > 0
                        text: qsTr("Create an account on this server")
                        onClicked: session.openContentLink(root.flow.createAccountUrl)
                    }
                }
                Button {
                    flat: true
                    visible: root.offersGuest
                    text: qsTr("Read without signing in")
                    onClicked: root.afterPledge("look")
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: root.flow ? root.flow.foundAt : ""
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
            }

            // -- Authorising -----------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.authorising
                spacing: Theme.s2
                RowLayout {
                    spacing: Theme.s3
                    BusyIndicator {
                        running: root.authorising
                        implicitWidth: 22
                        implicitHeight: 22
                    }
                    Text {
                        text: qsTr("Waiting for your server…")
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Finish in the browser and you'll come straight back here.")
                    color: Theme.tertiaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                Button {
                    flat: true
                    text: qsTr("Cancel")
                    onClicked: { root.flow.cancel(); root.cancelRequested() }
                }
            }

            // -- Failed ----------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.failed
                spacing: Theme.s2
                Text {
                    Layout.fillWidth: true
                    text: root.flow ? root.flow.errorMessage : ""
                    color: Theme.destructive
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                Button {
                    flat: true
                    visible: root.flow !== null && root.flow.attempted.length > 0
                    text: (attemptedList.visible ? "▾ " : "▸ ") + qsTr("What was tried")
                    onClicked: attemptedList.visible = !attemptedList.visible
                }
                Column {
                    id: attemptedList
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s3
                    visible: false
                    Repeater {
                        model: root.flow ? root.flow.attempted : []
                        delegate: Text {
                            required property string modelData
                            text: modelData
                            color: Theme.secondaryLabel
                            font.family: "monospace"
                            font.pointSize: Theme.caption
                        }
                    }
                }
                RowLayout {
                    spacing: Theme.s2
                    Button {
                        text: qsTr("Try again")
                        enabled: continueButton.enabled
                        onClicked: root.afterPledge("probe")
                    }
                    Button {
                        flat: true
                        visible: root.flow !== null && root.flow.offersServerSnippet
                        text: qsTr("Copy server setup instructions")
                        onClicked: { root.flow.copyServerSnippet(); root.copied = true }
                    }
                }
                Text {
                    visible: root.copied
                    text: qsTr("Instructions copied")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                }
                Button {
                    flat: true
                    text: (advanced.visible ? "▾ " : "▸ ") + qsTr("Advanced")
                    onClicked: advanced.visible = !advanced.visible
                }
                ColumnLayout {
                    id: advanced
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s3
                    visible: false
                    spacing: Theme.s1
                    Text {
                        text: qsTr("API address")
                        color: Theme.label
                        font.pointSize: Theme.caption
                        font.bold: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.s2
                        TextField {
                            id: manualField
                            Layout.fillWidth: true
                            placeholderText: "https://cloud.example.com/index.php/apps/social/"
                            selectByMouse: true
                            Accessible.name: qsTr("API address")
                            onAccepted: if (text.length > 0) root.afterPledge("manual")
                        }
                        Button {
                            text: qsTr("Use this address")
                            enabled: manualField.text.length > 0
                            onClicked: root.afterPledge("manual")
                        }
                    }
                }
            }
        }
    }
}
