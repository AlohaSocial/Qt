// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G40 — which servers a post of one's own was delivered to, and which not.
ServerPageWindow {
    id: root
    title: qsTr("Delivery")
    width: 460
    height: 480
    /// {status: id}
    property var about: ({})
    property var report: null

    onLoadRequested: {
        const id = root.about.status
        root.report = null
        root.ask(session.pages.delivery(id), (data) => { if (id === root.about.status) root.report = data })
    }

    function state(name) {
        return ({ delivered: qsTr("Delivered"), sending: qsTr("Sending"), waiting: qsTr("Waiting"),
                  failing: qsTr("Failing"), abandoned: qsTr("Given up") })[name] || name
    }

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        visible: root.report !== null
        text: !root.report ? "" : root.report.total === 0 ? qsTr("No servers to deliver to yet.")
              : qsTr("Delivered to %1 of %n server(s).", "", root.report.total).arg(root.report.delivered)
        color: Theme.label
        font.pointSize: Theme.body
        wrapMode: Text.Wrap
    }
    Repeater {
        model: root.report ? root.report.instances : []
        delegate: ColumnLayout {
            id: server
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            Text {
                Layout.fillWidth: true
                text: server.modelData.host
                textFormat: Text.PlainText
                color: Theme.label
                font.pointSize: Theme.footnote
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: [root.state(server.modelData.state),
                       server.modelData.tries > 1 ? qsTr("%n tries", "", server.modelData.tries) : "",
                       server.modelData.last > 0 ? new Date(server.modelData.last * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""]
                      .filter((t) => t.length > 0).join(" · ")
                textFormat: Text.PlainText
                color: server.modelData.state === "failing" || server.modelData.state === "abandoned"
                       ? Theme.destructive : Theme.tertiaryLabel
                font.pointSize: Theme.caption
                elide: Text.ElideRight
            }
        }
    }
    SettingsHint {
        visible: !!root.report && root.report.retention > 0 && root.report.total > 0
        text: visible ? qsTr("Rows are kept for %n days.", "", Math.max(1, Math.round(root.report.retention / 86400))) : ""
    }
}
