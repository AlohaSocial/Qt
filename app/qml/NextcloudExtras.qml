// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Batch 11 — the window's Nextcloud Social sheets: statistics (G62), the
// year in review (G63), where a post was delivered (G40).
Item {
    id: root

    function openStatistics() { stats.load(30); stats.open() }
    function openYear() { year.load(); year.open() }
    function openDelivery(statusId) { delivery.load(statusId); delivery.open() }

    // -- G62 --------------------------------------------------------------------
    Dialog {
        id: stats
        property var data: ({})
        property int days: 30
        function load(days) {
            stats.days = days
            const call = session.api("GET", "api/v1/statistics?days=" + days)
            call.finished.connect((ok, d) => { if (ok) stats.data = d })
        }
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: Math.min(parent.width - 60, 620)
        height: Math.min(parent.height - 60, 520)
        modal: true
        title: qsTr("Statistics")
        standardButtons: Dialog.Close
        // The series the server sends, whatever it names them: the first
        // array of numbers (or of {count}) is drawn as bars.
        readonly property var series: {
            const d = stats.data
            for (const k in d) {
                const v = d[k]
                if ((v !== null && typeof v === "object" && typeof v.length === "number") && v.length > 0) {
                    return { name: k, values: v.map((x) => typeof x === "number" ? x
                                                      : (x.count !== undefined ? x.count : (x.value || 0))) }
                }
            }
            return { name: "", values: [] }
        }
        readonly property var totals: {
            const out = []
            const d = stats.data
            for (const k in d) if (typeof d[k] === "number") out.push({ name: k, value: d[k] })
            return out
        }
        contentItem: ColumnLayout {
            spacing: Theme.s2
            RowLayout {
                Repeater {
                    model: [7, 30, 90]
                    delegate: Button {
                        required property int modelData
                        text: qsTr("%n days", "", modelData)
                        flat: true
                        checkable: true
                        checked: stats.days === modelData
                        onClicked: stats.load(modelData)
                    }
                }
                Item { Layout.fillWidth: true }
                Button { text: qsTr("Export as CSV…"); onClicked: csvFile.open() }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.s4
                Repeater {
                    model: stats.totals
                    delegate: Column {
                        required property var modelData
                        Text { text: modelData.value; color: Theme.label; font.pointSize: Theme.title3; font.bold: true }
                        Text { text: modelData.name.replace(/_/g, " "); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
                    }
                }
            }
            Text { text: stats.series.name.replace(/_/g, " "); color: Theme.secondaryLabel; font.pointSize: Theme.caption }
            Row {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 2
                readonly property real peak: Math.max(1, ...stats.series.values)
                Repeater {
                    model: stats.series.values
                    delegate: Item {
                        required property real modelData
                        width: Math.max(2, (parent.width - 2 * stats.series.values.length) / Math.max(1, stats.series.values.length))
                        height: parent.height
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: parent.height * modelData / parent.parent.peak
                            radius: 2
                            color: Theme.accent
                        }
                        ToolTip.visible: barHover.hovered
                        ToolTip.text: String(modelData)
                        HoverHandler { id: barHover }
                    }
                }
            }
        }
        FileDialog {
            id: csvFile
            fileMode: FileDialog.SaveFile
            defaultSuffix: "csv"
            onAccepted: {
                const target = selectedFile
                const call = session.api("GET", "api/v1/statistics/export?days=" + stats.days)
                call.finished.connect((ok, d) => { if (ok) session.saveTextFile(target, typeof d === "string" ? d : JSON.stringify(d)) })
            }
        }
    }

    // -- G63 --------------------------------------------------------------------
    Dialog {
        id: year
        property var reports: []
        property int page: 0
        function load() {
            const call = session.api("GET", "api/v1/annual_reports")
            call.finished.connect((ok, d) => {
                if (ok) { year.reports = (typeof d.length === "number" && typeof d !== "string") ? Array.from(d) : Array.from(d.annual_reports || []); year.page = 0 }
            })
        }
        readonly property var current: year.reports.length > 0 ? year.reports[0] : null
        readonly property var cards: {
            const r = year.current
            if (!r) return []
            const out = []
            const data = r.data || r
            for (const k in data) {
                const v = data[k]
                if (typeof v === "number" || typeof v === "string") out.push({ title: k.replace(/_/g, " "), value: String(v) })
            }
            return out
        }
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: 420
        height: 480
        modal: true
        title: year.current ? qsTr("Your %1").arg(year.current.year) : qsTr("Your year")
        standardButtons: Dialog.Close
        onOpened: if (year.current) session.api("POST", "api/v1/annual_reports/" + year.current.year + "/read")
        contentItem: ColumnLayout {
            Rectangle {
                id: card
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 16
                gradient: Gradient {
                    GradientStop { position: 0; color: "#e8604c" }
                    GradientStop { position: 1; color: "#0f4c5c" }
                }
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: year.cards.length > 0 ? year.cards[year.page].value : qsTr("Not ready yet")
                        color: "white"
                        font.pointSize: Theme.title1 * 1.4
                        font.bold: true
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: year.cards.length > 0 ? year.cards[year.page].title : ""
                        color: "white"
                        font.pointSize: Theme.body
                    }
                }
                TapHandler { onTapped: if (year.cards.length > 0) year.page = (year.page + 1) % year.cards.length }
            }
            RowLayout {
                Text { Layout.fillWidth: true; text: year.cards.length > 0 ? (year.page + 1) + " / " + year.cards.length : ""
                       color: Theme.secondaryLabel; font.pointSize: Theme.caption }
                Button { text: qsTr("Save as image…"); enabled: year.cards.length > 0; onClicked: yearFile.open() }
            }
        }
        FileDialog {
            id: yearFile
            fileMode: FileDialog.SaveFile
            defaultSuffix: "png"
            onAccepted: {
                const target = selectedFile
                card.grabToImage((result) => {
                    session.toast(result.saveToFile(target) ? qsTr("Saved") : qsTr("Couldn't write the file"))
                }, Qt.size(1080, 1350))
            }
        }
    }

    // -- G40 --------------------------------------------------------------------
    Dialog {
        id: delivery
        property var rows: []
        function load(statusId) {
            delivery.rows = []
            const call = session.api("GET", "api/v1/statuses/" + statusId + "/delivery")
            call.finished.connect((ok, d) => { if (ok) delivery.rows = (typeof d.length === "number" && typeof d !== "string") ? Array.from(d) : Array.from(d.servers || d.deliveries || []) })
        }
        parent: Overlay.overlay
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2
        width: 440
        height: 400
        modal: true
        title: qsTr("Where this post went")
        standardButtons: Dialog.Close
        contentItem: ListView {
            clip: true
            model: delivery.rows
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width
                Text { Layout.fillWidth: true; text: modelData.host || modelData.server || modelData.domain || ""
                       color: Theme.label; font.pointSize: Theme.footnote; elide: Text.ElideRight }
                Text { text: modelData.state || modelData.status || ""; color: Theme.secondaryLabel
                       font.pointSize: Theme.caption }
            }
            Text { anchors.centerIn: parent; visible: parent.count === 0; text: qsTr("Nothing to show yet.")
                   color: Theme.tertiaryLabel; font.pointSize: Theme.footnote }
        }
    }
}
