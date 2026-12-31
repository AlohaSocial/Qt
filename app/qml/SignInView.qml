// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G06, 03 §10 — the whole of signing in: one field, one button, then the
// server's own page in the browser. Exactly one thing here is prominent,
// Continue; everything else is small, muted text. The content area when
// nothing is signed in; the body of the sign-in dialog for another account
// (G04) or an expired one.
Item {
    id: root

    /// session.signInFlow.
    property var flow: null
    /// session.pledge — Continue agrees to the community rules (G95).
    property var pledge: null
    /// The window's own screen, not a dialog over it: offers reading a
    /// server without an account, and a Cancel of its own while waiting.
    property bool standalone: false

    readonly property int phase: root.flow ? root.flow.phase : 0
    // SignInController.Phase.
    readonly property bool authorising: root.phase === 3
    readonly property bool failed: root.phase === 4
    readonly property bool working: root.flow !== null && root.flow.working
    readonly property string purpose: root.flow ? root.flow.purpose : "first"
    property bool copied: false

    implicitWidth: 440
    implicitHeight: column.implicitHeight + Theme.s6 * 2

    function focusField() { if (!root.working) field.forceActiveFocus() }

    function submit(look) {
        if (root.working) return
        if (field.text.trim().length === 0) {
            field.forceActiveFocus()
            return
        }
        // Continuing is agreeing to the rules the line under the button
        // links to, made here instead of on a page of its own.
        if (root.pledge) root.pledge.accept()
        root.copied = false
        if (look) root.flow.lookAt(field.text)
        else root.flow.connectTo(field.text)
    }

    Connections {
        target: root.flow
        function onStarted(address) {
            field.text = address
            manualField.text = ""
            advanced.shown = false
            root.copied = false
        }
    }

    CommunityRulesDialog {
        id: rulesDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
    }
    AccountHelpDialog {
        id: accountHelp
        parent: Overlay.overlay
        anchors.centerIn: parent
        listed: session.directory.offered
        onListRequested: { directoryLoader.active = true; directoryLoader.item.open() }
        onLinkRequested: (address) => session.openContentLink(address)
    }
    // Made when it is asked for: most people sign in without it.
    Loader {
        id: directoryLoader
        active: false
        sourceComponent: ServerDirectoryDialog {
            directory: session.directory
            parent: Overlay.overlay
            anchors.centerIn: parent
            onAddressRequested: root.focusField()
            onRulesRequested: rulesDialog.open()
            onServerChosen: (domain, now) => {
                if (root.failed) root.flow.reset()
                field.text = domain
                if (now) root.submit(false)
                else continueButton.forceActiveFocus()
            }
        }
    }

    /// A small text button: the second thing to do, never the first.
    component QuietButton: Button {
        flat: true
        font.pointSize: Theme.caption
        palette.buttonText: Theme.secondaryLabel
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        // Centred with room around it, and scrolling where the window is
        // lower than its content.
        contentWidth: width
        contentHeight: Math.max(height, column.implicitHeight + Theme.s6 * 2)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar {}

        Item {
            width: scroll.width
            height: scroll.contentHeight

            ColumnLayout {
                id: column
                anchors.centerIn: parent
                width: Math.min(360, parent.width - Theme.s5 * 2)
                spacing: Theme.s3

                Image {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    source: "qrc:/icons/window-256.png"
                    sourceSize: Qt.size(128, 128)
                    Accessible.ignored: true
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.purpose === "again" ? qsTr("Sign in again")
                        : root.purpose === "add" ? qsTr("Add account")
                        : qsTr("A calmer client for the social web.")
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.title3
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                // Whose sign-in this is, so the page that follows is not a
                // surprise, and so it is clear nothing was lost.
                Text {
                    Layout.fillWidth: true
                    visible: root.purpose === "again"
                    horizontalAlignment: Text.AlignHCenter
                    text: root.flow ? qsTr("Sign in as %1 to continue. Your posts and drafts are still here.")
                                          .arg(root.flow.againHandle) : ""
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }

                // -- The field, and one line under it when it did not work --
                TextField {
                    id: field
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.s2
                    enabled: !root.working
                    placeholderText: qsTr("cloud.example.com or @you@cloud.example.com")
                    selectByMouse: true
                    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                    Accessible.name: qsTr("Your server")
                    onAccepted: root.submit(false)
                    // Editing after a failure clears its line rather than
                    // leaving a stale explanation under a new address.
                    onTextEdited: if (root.failed) root.flow.reset()
                }
                Text {
                    id: errorLine
                    Layout.fillWidth: true
                    visible: root.failed && text.length > 0
                    text: root.flow ? root.flow.errorMessage : ""
                    textFormat: Text.PlainText
                    color: Theme.destructive
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                }

                // Continue turns into its own progress: no screen for
                // "looking", the button says it is working.
                Button {
                    id: continueButton
                    Layout.fillWidth: true
                    highlighted: true
                    text: root.working ? qsTr("Connecting…") : qsTr("Continue")
                    onClicked: root.submit(false)
                    BusyIndicator {
                        anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: Theme.s2 }
                        width: 18
                        height: 18
                        padding: 0
                        running: root.working
                        visible: root.working
                        palette.windowText: continueButton.palette.highlightedText
                        Accessible.ignored: true
                    }
                }

                // -- Waiting ------------------------------------------------
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.working
                    spacing: Theme.s1
                    Text {
                        Layout.fillWidth: true
                        visible: root.authorising
                        horizontalAlignment: Text.AlignHCenter
                        text: root.flow && root.flow.browserDidNotOpen
                              ? qsTr("Your browser didn't open. Copy the link and open it yourself, then come back here.")
                              : qsTr("Finish in the browser and you'll come straight back here.")
                        textFormat: Text.PlainText
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: Theme.s1
                        QuietButton {
                            visible: root.flow !== null && root.flow.approvalUrl.length > 0
                            text: root.copied ? qsTr("Link copied") : qsTr("Copy link")
                            onClicked: { root.flow.copyApprovalLink(); root.copied = true }
                        }
                        QuietButton {
                            visible: root.standalone
                            text: qsTr("Cancel")
                            onClicked: { root.flow.cancel(); field.forceActiveFocus() }
                        }
                    }
                }

                // -- For whoever runs the server ---------------------------
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.failed
                    spacing: 0
                    QuietButton {
                        visible: root.flow !== null && root.flow.offersServerSnippet
                        text: root.copied ? qsTr("Instructions copied")
                                          : qsTr("Copy setup instructions for the admin")
                        onClicked: { root.flow.copyServerSnippet(); root.copied = true }
                    }
                    QuietButton {
                        text: (advanced.shown ? "▾ " : "▸ ") + qsTr("Advanced")
                        Accessible.name: qsTr("Advanced")
                        onClicked: advanced.shown = !advanced.shown
                    }
                    RowLayout {
                        id: advanced
                        property bool shown: false
                        Layout.fillWidth: true
                        visible: advanced.shown
                        spacing: Theme.s2
                        TextField {
                            id: manualField
                            Layout.fillWidth: true
                            placeholderText: "https://cloud.example.com/index.php/apps/social/"
                            selectByMouse: true
                            font.pointSize: Theme.caption
                            Accessible.name: qsTr("API address")
                            onAccepted: manualButton.clicked()
                        }
                        QuietButton {
                            id: manualButton
                            text: qsTr("Use this address")
                            enabled: manualField.text.trim().length > 0
                            onClicked: {
                                if (manualField.text.trim().length === 0) return
                                if (root.pledge) root.pledge.accept()
                                root.flow.useManualBase(manualField.text)
                            }
                        }
                    }
                }

                // -- The small print ----------------------------------------
                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.s3
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Works with Nextcloud and Mastodon servers.")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                // The whole line is the button: a link inside running text
                // is too small a target.
                AbstractButton {
                    id: rulesLink
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: column.width
                    padding: Theme.s1
                    onClicked: rulesDialog.open()
                    Accessible.role: Accessible.Link
                    Accessible.name: rulesText.plain
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle {
                        radius: 4
                        color: "transparent"
                        border.width: rulesLink.visualFocus ? 2 : 0
                        border.color: Theme.accent
                    }
                    contentItem: Text {
                        id: rulesText
                        readonly property string plain: qsTr("By continuing you agree to the %1.")
                                                            .arg(qsTr("community rules"))
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("By continuing you agree to the %1.")
                                  .arg("<font color=\"" + Theme.accent + "\">" + qsTr("community rules") + "</font>")
                        textFormat: Text.StyledText
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
                QuietButton {
                    id: whatIsAServer
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("What's a server?")
                    onClicked: serverPopup.open()
                    Popup {
                        id: serverPopup
                        y: whatIsAServer.height
                        x: (whatIsAServer.width - width) / 2
                        width: Math.min(320, column.width)
                        padding: Theme.s4
                        contentItem: Text {
                            text: qsTr("A server is where your account lives. It can be a Nextcloud with Aloha "
                                       + "Social, a Mastodon server, or any server that speaks the Mastodon API.")
                                  + "\n\n" + qsTr("Accounts are created on the server, not in this app.")
                            textFormat: Text.PlainText
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                    }
                }
                QuietButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.purpose !== "again"
                    text: qsTr("Don't have an account yet?")
                    onClicked: accountHelp.open()
                }
                QuietButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.standalone && root.purpose === "first" && !root.working
                    text: qsTr("Read without signing in")
                    onClicked: root.submit(true)
                }
            }
        }
    }
}
