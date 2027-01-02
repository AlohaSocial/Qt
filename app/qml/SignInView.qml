// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G06, 03 §10 — the first screen: what this app is, and three ways to start:
// an account that exists, a server with free accounts, a server of one's own.
// Signing in is one field and one button, then the server's own page in the
// browser. The content area when nothing is signed in; the body of the
// sign-in dialog for another account (G04) or an expired one, which begin at
// the field.
Item {
    id: root

    /// session.signInFlow.
    property var flow: null
    /// session.pledge — Continue agrees to the community rules (G95).
    property var pledge: null
    /// session.serverFinder.
    property var finder: null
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
    /// "choose" (the three ways), "signIn" (the field) or "find" (servers).
    property string page: "choose"
    readonly property bool showsServer: root.page === "find" && find.showsOne

    implicitWidth: 440
    implicitHeight: column.implicitHeight + Theme.s6 * 2

    function focusField() { if (!root.working && root.page === "signIn") field.forceActiveFocus() }

    function turnTo(page) {
        root.page = page
        scroll.contentY = 0
        root.focusField()
        if (page === "find") {
            root.finder.showList()
            root.finder.load()
        }
    }

    function goBack() {
        if (root.showsServer) root.finder.showList()
        else root.turnTo(root.purpose === "add" && root.page === "find" ? "signIn" : "choose")
    }

    function createAccount(domain) {
        if (root.working) return
        if (root.pledge) root.pledge.accept()
        root.copied = false
        // The same page as signing in: it says what it is waiting for, and
        // what went wrong.
        root.turnTo("signIn")
        field.text = domain
        root.flow.createAccountAt(domain)
    }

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
            root.page = root.purpose === "first" && address.length === 0 ? "choose" : "signIn"
            manualField.text = ""
            advanced.shown = false
            root.copied = false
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
                width: Math.min(root.page === "signIn" ? 360 : 420, parent.width - Theme.s5 * 2)
                spacing: Theme.s3

                QuietButton {
                    // Where the choices were: nothing to go back to while
                    // the browser is out, or for an expired sign-in.
                    visible: !root.working && (root.page === "find"
                             || (root.page === "signIn" && root.purpose === "first"))
                    text: "‹ " + qsTr("Back")
                    Accessible.name: qsTr("Back")
                    onClicked: root.goBack()
                }
                Image {
                    visible: !root.showsServer
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    source: "qrc:/icons/window-256.png"
                    sourceSize: Qt.size(128, 128)
                    Accessible.ignored: true
                }
                Text {
                    Layout.fillWidth: true
                    visible: !root.showsServer
                    horizontalAlignment: Text.AlignHCenter
                    text: root.page === "choose" ? qsTr("A calmer and better social network")
                        : root.page === "find" ? qsTr("Servers with free accounts")
                        : root.purpose === "again" ? qsTr("Sign in again")
                        : root.purpose === "add" ? qsTr("Add account")
                        : qsTr("Sign in to your server")
                    textFormat: Text.PlainText
                    color: Theme.label
                    font.pointSize: Theme.title3
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.page === "choose"
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("A client for the social web")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.body
                    wrapMode: Text.Wrap
                }

                // -- The three ways to start ------------------------------
                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.s2
                    visible: root.page === "choose"
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Your account lives on a server. Through the Fediverse, you can follow and "
                               + "interact with people on other connected servers.")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.footnote
                    wrapMode: Text.Wrap
                }
                ChoiceButton {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.s2
                    visible: root.page === "choose"
                    picture: "person"
                    label: qsTr("I have an account")
                    detail: qsTr("Sign in to Aloha Social or another Mastodon-compatible Fediverse server.")
                    onClicked: root.turnTo("signIn")
                }
                ChoiceButton {
                    Layout.fillWidth: true
                    visible: root.page === "choose"
                    picture: "search"
                    label: qsTr("Find a server with free accounts")
                    detail: qsTr("No account yet? See who offers one, and pick a server you like.")
                    onClicked: root.turnTo("find")
                }
                ChoiceButton {
                    Layout.fillWidth: true
                    visible: root.page === "choose"
                    picture: "home"
                    label: qsTr("Run your own server")
                    detail: qsTr("Read how to host Aloha Social yourself.")
                    leadsTo: "external"
                    onClicked: session.openContentLink("https://aloha.social/docs/admin/")
                }

                FindServer {
                    id: find
                    Layout.fillWidth: true
                    visible: root.page === "find"
                    finder: root.finder
                    onCreateRequested: (domain) => root.createAccount(domain)
                    onLinkRequested: (address) => session.openContentLink(address)
                    onPageTurned: scroll.contentY = 0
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
                    visible: root.page === "signIn"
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
                    visible: root.page === "signIn" && root.failed && text.length > 0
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
                    visible: root.page === "signIn"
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

                Text {
                    Layout.fillWidth: true
                    visible: root.page === "signIn" && !root.working
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Your server's own page opens in the browser. You type your login and password "
                               + "there, never in this app, and come straight back.")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }

                // -- Waiting ------------------------------------------------
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.page === "signIn" && root.working
                    spacing: Theme.s1
                    Text {
                        Layout.fillWidth: true
                        visible: root.authorising
                        horizontalAlignment: Text.AlignHCenter
                        text: root.flow && root.flow.browserDidNotOpen
                              ? qsTr("Your browser didn't open. Copy the link and open it yourself, then come back here.")
                              : root.flow && root.flow.creatingAccount
                              ? qsTr("Create your account in the browser and you'll come straight back here. "
                                     + "If the server has to approve it first, sign in here once it is ready.")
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
                    visible: root.page === "signIn" && root.failed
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
                    visible: root.page === "signIn"
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Works with Aloha Social (via Nextcloud) and other Fediverse servers with a compatible Mastodon API.")
                    textFormat: Text.PlainText
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                CommunityRulesLine {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: column.width
                    visible: root.page === "signIn"
                }
                QuietButton {
                    id: whatIsAServer
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.page === "signIn"
                    text: qsTr("What's a server?")
                    onClicked: serverPopup.open()
                    Popup {
                        id: serverPopup
                        y: whatIsAServer.height
                        x: (whatIsAServer.width - width) / 2
                        width: Math.min(320, column.width)
                        padding: Theme.s4
                        contentItem: Text {
                            text: qsTr("A server is where your account lives. Sign in to Aloha Social on Nextcloud, "
                                       + "Mastodon, or another Fediverse server with a compatible Mastodon API. "
                                       + "The features available depend on your server.")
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
                    visible: root.page === "signIn" && root.purpose !== "again" && !root.working
                    text: qsTr("Don't have an account yet?")
                    onClicked: root.turnTo("find")
                }
                QuietButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.page === "signIn" && root.standalone && root.purpose === "first" && !root.working
                    text: qsTr("Read without signing in")
                    onClicked: root.submit(true)
                }
            }
        }
    }
}
