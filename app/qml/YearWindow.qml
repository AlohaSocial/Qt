// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// G63 — the year in review, one card at a time as in the Apple app: what was
// written, month by month, the hashtags, the posts that went furthest. The
// arrows, a click on the card and the arrow keys turn them; a card can be
// kept as a picture. Nothing moves on by itself.
ServerPageWindow {
    id: root
    title: qsTr("Your year")
    width: 460
    height: 700
    /// {year: 2026} to open on the one an activity announced.
    property var about: ({})
    property var reports: null
    property int year: 0
    property int page: 0
    readonly property var report: (root.reports || []).find((r) => r.year === root.year) || null
    readonly property var cards: {
        const r = root.report
        if (!r) return []
        const cards = ["opening"]
        if (r.posts > 0 || r.followers > 0) cards.push("numbers")
        if (r.months.some((m) => m.statuses > 0)) cards.push("months")
        if (r.hashtags.length > 0) cards.push("hashtags")
        if (r.best.length > 0) cards.push("best")
        cards.push("closing")
        return cards
    }
    readonly property string card: root.cards[root.page] || ""
    readonly property int busiest: {
        const months = root.report ? root.report.months : []
        let best = -1
        months.forEach((m, i) => { if (m.statuses > 0 && (best < 0 || m.statuses > months[best].statuses)) best = i })
        return best < 0 ? 0 : parseInt(months[best].month)
    }

    signal openPost(string id)

    onLoadRequested: root.ask(session.pages.annualReports(), (data) => {
        root.reports = data
        const wanted = data.find((r) => r.year === root.about.year)
        root.choose(data.length > 0 ? (wanted || data[0]).year : 0)
    })
    function choose(year) {
        root.year = year
        root.page = 0
        if (year > 0) session.pages.markAnnualReportRead(year)
    }
    function turn(by) { root.page = Math.max(0, Math.min(root.cards.length - 1, root.page + by)) }
    function monthName(month) { return Qt.locale().standaloneMonthName(month - 1, Locale.LongFormat) }
    function number(value) { return Number(value).toLocaleString(Qt.locale(), "f", 0) }

    Shortcut { sequence: "Left"; onActivated: root.turn(root.LayoutMirroring.enabled ? 1 : -1) }
    Shortcut { sequence: "Right"; onActivated: root.turn(root.LayoutMirroring.enabled ? -1 : 1) }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.reports !== null && root.reports.length === 0
        spacing: Theme.s1
        PageHeading { text: qsTr("No year to look back on yet") }
        SettingsHint { text: qsTr("A year you posted in gets a report. Come back once you have written something.") }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.report !== null
        spacing: Theme.s3

        ComboBox {
            visible: !!root.reports && root.reports.length > 1
            model: (root.reports || []).map((r) => String(r.year))
            currentIndex: (root.reports || []).findIndex((r) => r.year === root.year)
            onActivated: (index) => root.choose(root.reports[index].year)
            Accessible.name: qsTr("Year")
        }
        // Which card this is; the text below says it too.
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: root.cards.length
                delegate: Rectangle {
                    required property int index
                    Layout.fillWidth: true
                    implicitHeight: 3
                    radius: 1.5
                    color: index <= root.page ? Theme.label : Theme.separator
                }
            }
        }
        Rectangle {
            id: picture
            Layout.fillWidth: true
            Layout.preferredHeight: 460
            radius: 16
            color: Theme.surfaceRaised
            border.width: 1
            border.color: Theme.separator
            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Card %1 of %2").arg(root.page + 1).arg(root.cards.length)
            TapHandler { onTapped: root.turn(1) }

            ColumnLayout {
                anchors { left: parent.left; right: parent.right; margins: Theme.s5; verticalCenter: parent.verticalCenter }
                spacing: Theme.s3

                component Big: Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    color: Theme.label
                    font.pointSize: Theme.title1 * 1.3
                    font.weight: Font.Bold
                    wrapMode: Text.Wrap
                }
                component Small: Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.body
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    visible: root.card === "opening"
                    spacing: 0
                    Small { text: qsTr("Your year") }
                    Big { text: root.year; font.pointSize: Theme.title1 * 2.4; color: Theme.accent }
                    Small { text: session.handle; textFormat: Text.PlainText }
                }
                ColumnLayout {
                    visible: root.card === "numbers"
                    spacing: 0
                    // "Show numbers" off is meant for these too.
                    Big { visible: settings.showCounts; text: root.report ? root.number(root.report.posts) : "" }
                    Small { visible: settings.showCounts; text: qsTr("posts written"); bottomPadding: Theme.s4 }
                    Big { visible: settings.showCounts && !!root.report && root.report.followers > 0
                          text: root.report ? root.number(root.report.followers) : "" }
                    Small { visible: settings.showCounts && !!root.report && root.report.followers > 0
                            text: qsTr("new followers"); bottomPadding: Theme.s4 }
                    Big { visible: root.busiest > 0; text: root.busiest > 0 ? root.monthName(root.busiest) : "" }
                    Small { visible: root.busiest > 0; text: qsTr("was your busiest month") }
                }
                ColumnLayout {
                    visible: root.card === "months"
                    spacing: Theme.s3
                    Big { text: qsTr("Month by month") }
                    BarChart {
                        title: qsTr("Posts per month")
                        points: !root.report ? [] : root.report.months.map((m) => ({
                            label: Qt.locale().standaloneMonthName(m.month - 1, Locale.ShortFormat),
                            name: root.monthName(m.month), value: m.statuses }))
                    }
                    Small { visible: root.busiest > 0
                            text: root.busiest > 0 ? qsTr("Most of it in %1.").arg(root.monthName(root.busiest)) : "" }
                }
                ColumnLayout {
                    visible: root.card === "hashtags"
                    spacing: Theme.s3
                    Big { text: qsTr("What you wrote about") }
                    CountedRows {
                        rows: !root.report ? [] : root.report.hashtags.slice(0, 5).map((t) => ({
                            name: "#" + t.name, value: settings.showCounts ? qsTr("%n post(s)", "", t.count) : "" }))
                    }
                }
                ColumnLayout {
                    visible: root.card === "best"
                    spacing: Theme.s3
                    Big { text: qsTr("How far they went") }
                    Repeater {
                        model: root.report ? root.report.best : []
                        delegate: ItemDelegate {
                            id: best
                            required property var modelData
                            Layout.fillWidth: true
                            text: Theme.plain(best.modelData.excerpt || qsTr("A post without words"))
                            onClicked: root.openPost(best.modelData.status.id)
                            contentItem: ColumnLayout {
                                spacing: 2
                                Text {
                                    textFormat: Text.PlainText
                                    text: ({ by_reblogs: qsTr("Boosted most"), by_replies: qsTr("Most replied to"),
                                             by_favourites: qsTr("Most favorited") })[best.modelData.kind]
                                    color: Theme.accent
                                    font.pointSize: Theme.caption
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: best.text
                                    textFormat: Text.PlainText
                                    color: Theme.label
                                    font.pointSize: Theme.footnote
                                    elide: Text.ElideRight
                                    maximumLineCount: 3
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: root.card === "closing"
                    spacing: Theme.s2
                    Big { text: qsTr("That was %1.").arg(root.year) }
                    Small { text: qsTr("Thank you for writing, reading and passing things on.") }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Button {
                text: qsTr("Back")
                flat: true
                enabled: root.page > 0
                Accessible.name: qsTr("Previous card")
                onClicked: root.turn(-1)
            }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Save as image…"); flat: true; onClicked: file.ask() }
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Next")
                flat: true
                enabled: root.page < root.cards.length - 1
                Accessible.name: qsTr("Next card")
                onClicked: root.turn(1)
            }
        }
    }

    FileDialog {
        id: file
        function ask() {
            file.selectedFile = session.pages.suggestedFile(String(root.year), "png")
            file.open()
        }
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("Pictures (*.png)")]
        onAccepted: {
            const target = file.selectedFile
            picture.grabToImage((result) => {
                if (!result.saveToFile(target)) root.error = qsTr("The picture couldn't be saved there.")
            }, Qt.size(picture.width * 2, picture.height * 2))
        }
    }
}
