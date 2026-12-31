// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// G62 — how the account is doing, counted by its server over the period
// chosen: the same parts, in the same order, as the Apple app shows.
ServerPageWindow {
    id: root
    title: qsTr("Statistics")
    property int days: 90
    property var data: null
    property string said: ""
    readonly property var windows: [
        { days: 30, title: qsTr("30 days") }, { days: 90, title: qsTr("90 days") },
        { days: 365, title: qsTr("A year") }, { days: 0, title: qsTr("All time") }
    ]
    readonly property bool empty: !!root.data && root.data.posts.total === 0

    signal openPost(string id)

    onLoadRequested: root.count(false)
    function count(fresh) {
        root.said = ""
        const asked = root.days
        root.ask(session.pages.statistics(asked, fresh), (data) => {
            // A slower answer for the period chosen before.
            if (asked === root.days) root.data = data
        })
    }

    function number(value) { return Number(value || 0).toLocaleString(Qt.locale(), "f", 0) }
    function decimal(value) { return Number(value || 0).toLocaleString(Qt.locale(), "f", 1) }
    /// {"2026-03": 5} as the points of a chart.
    function months(counts) {
        return Object.keys(counts || {}).sort().map((key) => {
            const year = parseInt(key), month = parseInt(key.slice(5)) - 1
            return { label: Qt.locale().standaloneMonthName(month, Locale.ShortFormat) + " " + String(year).slice(2),
                     name: Qt.locale().standaloneMonthName(month, Locale.LongFormat) + " " + year,
                     value: counts[key] }
        })
    }
    function counted(rows, prefix) {
        return (rows || []).map((r) => ({ name: (prefix || "") + (r.name || r.host), value: root.number(r.count) }))
    }
    function language(code) {
        const name = Qt.locale(code).nativeLanguageName
        return name.length > 0 && Qt.locale(code).name !== "C" ? name : code
    }
    function partners(rows) {
        return (rows || []).map((r) => ({ name: r.account.startsWith("@") ? r.account : "@" + r.account,
                                          value: qsTr("%n reply(s)", "", r.replies) }))
    }

    component Tile: ColumnLayout {
        id: tile
        property string value: ""
        property string label: ""
        spacing: 0
        Accessible.role: Accessible.StaticText
        Accessible.name: tile.label + ": " + tile.value
        Text { textFormat: Text.PlainText; text: tile.value; color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }
        Text { textFormat: Text.PlainText; text: tile.label; color: Theme.secondaryLabel; font.pointSize: Theme.caption }
    }
    component Tiles: Flow { Layout.fillWidth: true; spacing: Theme.s5 }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s1
        Repeater {
            model: root.windows
            delegate: Button {
                required property var modelData
                text: modelData.title
                flat: true
                checkable: true
                checked: root.days === modelData.days
                autoExclusive: true
                onClicked: { root.days = modelData.days; root.count(false) }
            }
        }
        Item { Layout.fillWidth: true }
        Button {
            text: qsTr("Count again")
            flat: true
            enabled: root.pending === 0
            onClicked: root.count(true)
        }
        Button { text: qsTr("Export as CSV…"); flat: true; onClicked: csvFile.ask() }
    }
    SettingsHint { visible: root.said.length > 0; text: root.said; textFormat: Text.PlainText }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.empty
        spacing: Theme.s1
        PageHeading { text: qsTr("Nothing to count yet") }
        SettingsHint { text: qsTr("Post something and come back.") }
    }

    Loader {
        Layout.fillWidth: true
        active: !!root.data && !root.empty
        visible: active
        sourceComponent: ColumnLayout {
            id: page
            readonly property var d: root.data
            spacing: Theme.s3

            Tiles {
                Tile { value: root.number(page.d.posts.total); label: qsTr("Posts") }
                Tile { value: root.number(page.d.account.followers); label: qsTr("Followers") }
                Tile { value: root.number(page.d.account.following); label: qsTr("Following") }
            }
            SettingsHint {
                visible: page.d.window.capped
                text: qsTr("Counted the most recent %n post(s); older ones are left out.", "", page.d.window.counted)
            }

            PageHeading { text: qsTr("Engagement") }
            Tiles {
                Tile { value: root.number(page.d.engagement.likes); label: qsTr("Favorites") }
                Tile { value: root.number(page.d.engagement.boosts); label: qsTr("Boosts") }
                Tile { value: root.number(page.d.engagement.replies); label: qsTr("Replies") }
                Tile { value: root.number(page.d.engagement.quotes); label: qsTr("Quotes") }
                Tile { value: qsTr("%1%").arg(root.decimal(page.d.rates.per_follower)); label: qsTr("Per follower") }
                Tile { value: root.decimal(page.d.rates.per_post); label: qsTr("Per post") }
                Tile { value: root.number(page.d.rates.silent); label: qsTr("Posts with no reply") }
            }

            ColumnLayout {
                visible: page.d.media.images > 0
                spacing: Theme.s1
                PageHeading { text: qsTr("Photos with a description") }
                Tile {
                    value: qsTr("%1%").arg(root.number(page.d.media.described_share))
                    label: qsTr("%1 of %2").arg(root.number(page.d.media.described)).arg(root.number(page.d.media.images))
                }
            }

            PageHeading { text: qsTr("Posts by month") }
            BarChart { points: root.months(page.d.by_month) }
            PageHeading { text: qsTr("Engagement by month") }
            BarChart { points: root.months(page.d.engagement_by_month) }

            // Three charts and not three colours in one: each is read alone.
            PageHeading { text: qsTr("Posts, replies and boosts") }
            BarChart { title: qsTr("Posts"); points: root.months(page.d.activity.originals) }
            BarChart { title: qsTr("Replies"); points: root.months(page.d.activity.replies) }
            BarChart { title: qsTr("Boosts"); points: root.months(page.d.activity.boosts) }

            CountedRows {
                title: qsTr("Who could see them")
                rows: [["public", qsTr("Public")], ["unlisted", qsTr("Unlisted")], ["private", qsTr("Followers")],
                       ["followers", qsTr("Followers")], ["direct", qsTr("Direct message")]]
                      .filter((v) => page.d.visibility[v[0]] > 0)
                      .map((v) => ({ name: v[1], value: root.number(page.d.visibility[v[0]]) }))
            }

            PageHeading { text: qsTr("Rhythm") }
            Tiles {
                Tile { value: root.number(page.d.consistency.active_days); label: qsTr("Days with a post") }
                Tile { value: qsTr("%n days", "", page.d.consistency.streak); label: qsTr("Longest streak") }
                Tile { value: qsTr("%n days", "", page.d.consistency.longest_gap); label: qsTr("Longest quiet spell") }
            }

            CountedRows { title: qsTr("Hashtags"); rows: root.counted(page.d.hashtags, "#") }
            CountedRows {
                title: qsTr("Languages")
                rows: page.d.languages.map((l) => ({ name: root.language(l.name), value: root.number(l.count) }))
            }
            CountedRows { title: qsTr("Sites you link to"); rows: root.counted(page.d.domains) }

            PageHeading { visible: page.d.best.length > 0; text: qsTr("What did best") }
            Repeater {
                model: page.d.best
                delegate: ItemDelegate {
                    id: best
                    required property var modelData
                    Layout.fillWidth: true
                    text: Theme.plain(best.modelData.excerpt || qsTr("A post without words"))
                    onClicked: root.openPost(best.modelData.id)
                    contentItem: ColumnLayout {
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            text: best.text
                            textFormat: Text.PlainText
                            color: Theme.label
                            font.pointSize: Theme.footnote
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: [new Date(best.modelData.published_at).toLocaleDateString(Qt.locale(), Locale.ShortFormat),
                                   qsTr("%n favorite(s)", "", best.modelData.likes), qsTr("%n boost(s)", "", best.modelData.boosts),
                                   qsTr("%n reply(s)", "", best.modelData.replies)].join(" · ")
                            color: Theme.tertiaryLabel
                            font.pointSize: Theme.caption
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            PageHeading {
                visible: page.d.partners.inbound.length + page.d.partners.outbound.length > 0
                text: qsTr("Conversations")
            }
            SettingsLabel { visible: page.d.partners.inbound.length > 0; text: qsTr("Who replies to you") }
            CountedRows { rows: root.partners(page.d.partners.inbound) }
            SettingsLabel { visible: page.d.partners.outbound.length > 0; text: qsTr("Who you reply to") }
            CountedRows { rows: root.partners(page.d.partners.outbound) }

            CountedRows {
                title: qsTr("Where the answers came from")
                rows: root.counted(page.d.engagement_sources.servers)
            }
            CountedRows { title: qsTr("Your followers' servers"); rows: root.counted(page.d.audience.instances) }

            PageHeading { visible: page.d.reach.instances > 0; text: qsTr("How far they went") }
            Tile {
                visible: page.d.reach.instances > 0
                value: root.number(page.d.reach.instances)
                label: qsTr("Servers delivered to")
            }
        }
    }

    FileDialog {
        id: csvFile
        function ask() {
            csvFile.selectedFile = session.pages.suggestedFile("statistics", "csv")
            csvFile.open()
        }
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: [qsTr("CSV files (*.csv)")]
        onAccepted: {
            const file = csvFile.selectedFile
            root.ask(session.pages.exportStatistics(root.days, file), () => {
                root.said = qsTr("Saved as %1.").arg(decodeURIComponent(String(file)).split("/").pop())
            })
        }
    }
}
