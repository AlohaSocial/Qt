// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 03 §10 — a server for somebody without an account: the list of the Aloha
// Directory, one server of it, and from there to its sign-up page in the
// browser or on to signing in. Everything a server says about itself is
// plain text.
Dialog {
    id: root

    /// session.directory.
    required property var directory
    /// The server whose page is open, as directory.servers has it; null on
    /// the list.
    property var server: null
    readonly property bool confirmed: root.server !== null && root.directory.confirmed === root.server.domain
    readonly property bool asking: root.server !== null && root.directory.asking === root.server.domain

    /// The server to sign in to. `now`: straight on; otherwise the person is
    /// in the browser, making the account.
    signal serverChosen(string domain, bool now)
    /// Back to typing an address.
    signal addressRequested()
    signal rulesRequested()

    modal: true
    title: root.server === null ? qsTr("Servers in the Aloha Directory") : Theme.plain(root.server.name)
    width: Math.min(560, parent ? parent.width - Theme.s6 : 560)
    height: Math.min(720, parent ? parent.height - Theme.s6 : 720)
    closePolicy: Popup.CloseOnEscape

    onOpened: { root.server = null; root.directory.open(); root.focusList() }
    onClosed: root.directory.unchoose()

    function focusList() {
        if (list.count > 0) list.forceActiveFocus()
        else if (filter.visible) filter.forceActiveFocus()
    }
    function show(server) {
        root.directory.unchoose()
        root.server = server
        details.contentY = 0
        back.forceActiveFocus()
    }
    function leave() {
        root.directory.unchoose()
        root.server = null
        root.focusList()
    }

    Connections {
        target: root.directory
        // Full since the list was made: said over the list, where the others are.
        function onChanged() {
            if (root.directory.full.length > 0 && root.server !== null) {
                root.server = null
                root.focusList()
                fullLine.Accessible.announce(root.directory.full, Accessible.Assertive)
            }
        }
        function onServersChanged() {
            if (root.visible && root.server === null && list.count > 0 && !filter.activeFocus) root.focusList()
        }
    }

    component Fact: Text {
        Layout.fillWidth: true
        visible: text.length > 0
        textFormat: Text.PlainText
        color: Theme.secondaryLabel
        font.pointSize: Theme.footnote
        wrapMode: Text.Wrap
    }

    contentItem: StackLayout {
        currentIndex: root.server === null ? 0 : 1

        // -- The list -------------------------------------------------------
        ColumnLayout {
            spacing: Theme.s2

            Fact {
                text: qsTr("Your account lives on the server you pick. Each one is run by different people, and you can move your account later.")
            }
            CheckBox {
                id: filter
                visible: root.directory.listed > 0
                text: qsTr("Works with Bluesky")
                checked: root.directory.blueskyOnly
                onToggled: root.directory.blueskyOnly = checked
                Accessible.description: qsTr("Shows only servers that work with Bluesky")
            }
            Fact {
                id: fullLine
                text: root.directory.full
                color: Theme.destructive
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Fact {
                text: root.directory.note
                font.pointSize: Theme.caption
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: count > 0
                clip: true
                spacing: Theme.s1
                model: root.directory.servers
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                keyNavigationEnabled: true
                Accessible.role: Accessible.List
                Accessible.name: root.title
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: ItemDelegate {
                    id: row
                    required property var modelData
                    readonly property var facts: [row.modelData.languages, row.modelData.country].filter((f) => f.length > 0)
                    width: ListView.view.width
                    // The list is one stop for Tab; the arrows go through it.
                    focusPolicy: Qt.ClickFocus
                    text: Theme.plain(row.modelData.name)
                    onClicked: root.show(row.modelData)
                    Keys.onReturnPressed: row.click()
                    Keys.onEnterPressed: row.click()
                    Accessible.name: [row.modelData.name, row.modelData.suggested ? qsTr("Suggested") : "",
                                      row.modelData.domain, row.modelData.description]
                                     .concat(row.facts, [row.modelData.joining, row.modelData.bluesky])
                                     .filter((part) => part.length > 0).join(", ")

                    contentItem: RowLayout {
                        spacing: Theme.s3
                        // Drawn, not fetched: a picture would be one more
                        // request that says somebody is looking.
                        Avatar {
                            Layout.alignment: Qt.AlignTop
                            size: 40
                            initials: row.modelData.name.charAt(0).toUpperCase()
                            hue: row.modelData.domain.length * 37 % 360
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.s2
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: row.modelData.name
                                    color: Theme.label
                                    font.pointSize: Theme.body
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: row.modelData.suggested
                                    text: qsTr("Suggested")
                                    color: Theme.accent
                                    font.pointSize: Theme.caption
                                    font.weight: Font.DemiBold
                                }
                            }
                            Fact { text: row.modelData.domain; font.pointSize: Theme.caption }
                            Fact {
                                text: row.modelData.description
                                color: Theme.label
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }
                            Fact { text: row.facts.join(" · "); font.pointSize: Theme.caption }
                            Fact { text: row.modelData.joining; font.pointSize: Theme.caption }
                            Fact { text: row.modelData.bluesky; font.pointSize: Theme.caption }
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: row.activeFocus
                        radius: Theme.radius
                        color: "transparent"
                        border.width: 2
                        border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
                    }
                }
            }

            // Nothing to list: loading, failed, filtered out, or nobody there yet.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: list.count === 0
                spacing: Theme.s3
                Item { Layout.fillHeight: true }
                BusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.directory.loading
                    running: visible
                    Accessible.ignored: true
                }
                ListState {
                    Layout.fillWidth: true
                    loading: root.directory.loading
                    error: root.directory.error
                    busy: qsTr("Loading the list of servers…")
                    empty: root.directory.listed > 0 ? qsTr("No listed server works with Bluesky yet.")
                                                     : qsTr("No servers are listed yet.")
                    onRetry: root.directory.reload()
                }
                Fact {
                    visible: !root.directory.loading && root.directory.listed === 0
                    horizontalAlignment: Text.AlignHCenter
                    text: root.directory.error.length > 0
                          ? qsTr("The directory's website may still work, and any address you know does.")
                          : qsTr("The directory is new. If you know a server, or somebody invited you to one, type its address.")
                }
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: !root.directory.loading && root.directory.listed === 0
                    text: qsTr("Type an address")
                    onClicked: { root.close(); root.addressRequested() }
                }
                Item { Layout.fillHeight: true }
            }
        }

        // -- One server -----------------------------------------------------
        Flickable {
            id: details
            contentWidth: width
            contentHeight: page.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            // Tab reaches buttons below the edge; the page follows.
            readonly property Item focused: Window.activeFocusItem
            onFocusedChanged: Qt.callLater(details.follow)
            onContentHeightChanged: Qt.callLater(details.follow)
            function follow() {
                let inside = details.focused
                while (inside && inside !== page) inside = inside.parent
                if (!inside) return
                const top = details.focused.mapToItem(page, 0, 0).y
                details.contentY = Math.max(0, Math.min(top, Math.max(details.contentY, top + details.focused.height - details.height)))
            }

            ColumnLayout {
                id: page
                readonly property var about: root.server || ({})
                width: details.width - Theme.s3
                spacing: Theme.s2

                Button {
                    id: back
                    flat: true
                    text: qsTr("Back to the list")
                    onClicked: root.leave()
                }
                Fact { text: page.about.domain || "" }
                Fact { text: page.about.description || ""; color: Theme.label }
                Fact { text: page.about.about || ""; color: Theme.label }

                Fact {
                    Layout.topMargin: Theme.s2
                    text: page.about.languages ? qsTr("Languages: %1").arg(page.about.languages) : ""
                }
                Fact { text: page.about.country ? qsTr("Hosted in: %1").arg(page.about.country) : "" }
                Fact { text: page.about.operatorName ? qsTr("Run by: %1").arg(page.about.operatorName) : "" }
                Fact { text: page.about.minimumAge > 0 ? qsTr("Minimum age: %1").arg(page.about.minimumAge) : "" }
                Fact { text: page.about.joining || "" }
                Fact { text: page.about.bluesky || "" }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.s1
                    Button {
                        flat: true
                        visible: !!page.about.hasTerms
                        text: qsTr("Terms of use")
                        onClicked: root.directory.openTerms(root.server.domain)
                    }
                    Button {
                        flat: true
                        visible: !!page.about.hasPrivacy
                        text: qsTr("Privacy policy")
                        onClicked: root.directory.openPrivacy(root.server.domain)
                    }
                }

                // -- Joining ------------------------------------------------
                Fact {
                    visible: root.server !== null && !root.server.joinable
                    text: qsTr("This server takes no new people right now. If you have an account there, close this and type its address.")
                }
                Fact {
                    text: root.directory.chooseError
                    color: Theme.destructive
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                    onTextChanged: if (text.length > 0) Accessible.announce(text, Accessible.Assertive)
                }
                Button {
                    id: choose
                    Layout.fillWidth: true
                    visible: root.server !== null && root.server.joinable && !root.confirmed
                    enabled: !root.asking
                    highlighted: true
                    text: root.asking ? qsTr("Asking the server…") : qsTr("Choose this server")
                    onClicked: root.directory.choose(root.server.domain)
                }
                Fact {
                    visible: root.confirmed
                    text: root.directory.hasSignUpPage
                          ? qsTr("The server takes new people. Create your account in the browser, then come back here and continue.")
                          : qsTr("The server takes new people, but does not say where. Look for the sign-up on its own website, then come back here and continue.")
                    color: Theme.label
                }
                Button {
                    id: create
                    Layout.fillWidth: true
                    visible: root.confirmed && root.directory.hasSignUpPage
                    highlighted: true
                    text: qsTr("Create an account")
                    onClicked: {
                        const domain = root.server.domain
                        root.directory.createAccount()
                        root.close()
                        root.serverChosen(domain, false)
                    }
                    // Where the button that was pressed stood.
                    onVisibleChanged: if (visible) create.forceActiveFocus()
                }
                Button {
                    id: existing
                    Layout.fillWidth: true
                    visible: root.confirmed
                    text: qsTr("I already have an account")
                    onClicked: {
                        const domain = root.server.domain
                        root.close()
                        root.serverChosen(domain, true)
                    }
                    onVisibleChanged: if (visible && !root.directory.hasSignUpPage) existing.forceActiveFocus()
                }
                Fact {
                    visible: root.confirmed
                    text: qsTr("By continuing you agree to the %1.").arg(qsTr("community rules"))
                    font.pointSize: Theme.caption
                }
                Button {
                    visible: root.confirmed
                    flat: true
                    font.pointSize: Theme.caption
                    text: qsTr("Community rules")
                    onClicked: root.rulesRequested()
                }
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            flat: true
            text: qsTr("Open the directory's website")
            DialogButtonBox.buttonRole: DialogButtonBox.HelpRole
            onClicked: root.directory.openWebsite()
        }
        Button {
            text: qsTr("Close")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
