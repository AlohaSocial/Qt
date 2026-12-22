// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The starter packs, and one of them: who is in it, and following them all.
// Packs are put together by the server; there is no making one here.
ServerPageWindow {
    id: root
    title: root.slug.length > 0 && root.pack ? root.pack.name : qsTr("Starter packs")
    width: 520
    /// {pack: "slug"} for one, or nothing for the list.
    property var about: ({})
    property string slug: ""
    property var pack: null
    /// The handles followed, once the server has said.
    property var followed: null
    property bool following: false
    signal openProfile(string id)

    onLoadRequested: root.choose(root.about.pack || "")
    function choose(slug) {
        root.slug = slug
        root.pack = null
        root.followed = null
        if (slug.length === 0) list.reload()
        else root.ask(session.pages.starterPack(slug), (data) => { if (root.slug === slug) root.pack = data })
    }
    function followAll() {
        const slug = root.slug
        root.following = true
        root.ask(session.pages.followStarterPack(slug), (handles) => {
            root.following = false
            if (root.slug === slug) root.followed = handles
        }, (error) => { root.following = false; root.error = error })
    }

    StarterPacks {
        id: list
        visible: root.slug.length === 0
        automatic: false
        saysWhenEmpty: true
        onOpened: (slug) => root.choose(slug)
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.slug.length > 0
        spacing: Theme.s2
        Button {
            text: qsTr("All starter packs")
            icon.name: "go-previous"
            flat: true
            onClicked: root.choose("")
        }
        PageHeading { visible: !!root.pack; text: root.pack ? root.pack.name : ""; textFormat: Text.PlainText }
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.pack ? root.pack.description : ""
            textFormat: Text.PlainText
            color: Theme.label
            font.pointSize: Theme.footnote
            wrapMode: Text.Wrap
        }
        RowLayout {
            visible: !!root.pack && (root.pack.curator || "").length > 0
            Text {
                text: root.pack ? qsTr("Put together by %1").arg(root.pack.curator) : ""
                textFormat: Text.PlainText
                color: Theme.secondaryLabel
                font.pointSize: Theme.caption
            }
            Button {
                visible: !!root.pack && (root.pack.url || "").length > 0
                text: qsTr("See it there")
                flat: true
                onClicked: session.openUrl(root.pack.url)
            }
        }
        RowLayout {
            visible: !!root.pack && root.pack.accounts.length > 0
            spacing: Theme.s2
            Button {
                visible: root.followed === null
                text: root.following ? qsTr("Following everyone…") : qsTr("Follow everyone")
                highlighted: true
                enabled: !root.following
                onClicked: root.followAll()
            }
            Text {
                textFormat: Text.PlainText
                visible: root.followed !== null
                text: root.followed ? qsTr("Now following %n account(s)", "", root.followed.length) : ""
                color: Theme.label
                font.pointSize: Theme.footnote
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
        }
        Repeater {
            model: root.pack ? root.pack.accounts : []
            delegate: PersonLine {
                id: member
                required property var modelData
                person: member.modelData
                onClicked: root.openProfile(member.modelData.id)
            }
        }
        CountedRows {
            title: qsTr("Not here yet")
            rows: root.pack ? root.pack.unresolved.map((handle) => ({ name: handle, value: "" })) : []
        }
        SettingsHint {
            visible: !!root.pack && root.pack.unresolved.length > 0
            text: qsTr("Your server is fetching these accounts in the background; they'll be here next time. One whose server doesn't answer stays listed.")
        }
    }
}
