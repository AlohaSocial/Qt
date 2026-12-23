// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G85 — About this server: what it says about itself, its rules, its
// policies, who it federates with and refuses, and how busy it is. Each part
// the server does not publish is left out rather than shown empty.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("About This Server")
    width: 560
    height: 680
    minimumWidth: 420
    minimumHeight: 400
    color: Theme.background

    property var instance: ({})
    property var rules: []
    property string about: ""
    property string privacy: ""
    property string terms: ""
    property var peers: []
    property var activity: []
    property var blocks: []
    property bool loading: false
    property string error: ""

    function open() {
        root.show()
        root.raise()
        root.requestActivate()
        load()
    }

    // Only the first is essential: a server need not publish the others.
    function fetch(path, done, failed) {
        const call = session.api("GET", path)
        call.finished.connect((ok, data, error) => { if (ok) done(data); else if (failed) failed(error) })
    }

    // A list answer reaches QML as a sequence, not a JS Array.
    function list(d) { return d && typeof d.length === "number" && typeof d !== "string" ? Array.from(d) : [] }

    function load() {
        loading = true
        error = ""
        instance = ({}); rules = []; about = ""; privacy = ""; terms = ""
        peers = []; activity = []; blocks = []
        fetch("api/v2/instance", d => { root.instance = d; root.loading = false },
              error => { root.error = error; root.loading = false })
        fetch("api/v1/instance/rules", d => root.rules = list(d))
        fetch("api/v1/instance/extended_description", d => root.about = session.styledContent(d.content || ""))
        fetch("api/v1/instance/privacy_policy", d => root.privacy = session.styledContent(d.content || ""))
        fetch("api/v1/instance/terms_of_service", d => root.terms = session.styledContent(d.content || ""))
        fetch("api/v1/instance/peers", d => root.peers = list(d))
        fetch("api/v1/instance/activity", d => root.activity = list(d).slice(0, 4))
        fetch("api/v1/instance/domain_blocks", d => root.blocks = list(d))
    }

    component Heading: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.topMargin: Theme.s3
        color: Theme.label
        font.pointSize: Theme.headline
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    component Html: Text {
        Layout.fillWidth: true
        textFormat: Text.StyledText
        wrapMode: Text.Wrap
        color: Theme.label
        linkColor: Theme.accent
        font.pointSize: Theme.footnote
        onLinkActivated: (href) => session.openContentLink(href)
        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }
    component Collapsible: ColumnLayout {
        id: section
        property string title
        property string body
        property bool expanded: false
        Layout.fillWidth: true
        visible: body.length > 0
        spacing: Theme.s1
        Button {
            flat: true
            text: (section.expanded ? "▾  " : "▸  ") + section.title
            onClicked: section.expanded = !section.expanded
            Accessible.name: section.title
        }
        Html { visible: section.expanded; text: section.body; Layout.leftMargin: Theme.s3 }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width - Theme.s5 * 2
            x: Theme.s5
            y: Theme.s4
            spacing: Theme.s2

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.instance.title || session.serverName || ""
                color: Theme.label
                font.pointSize: Theme.title1
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: [root.instance.domain, root.instance.version ? qsTr("version %1").arg(root.instance.version) : ""]
                      .filter(s => s).join("  ·  ")
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                textFormat: Text.PlainText
                text: root.instance.description || ""
                color: Theme.label
                font.pointSize: Theme.body
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: !!(root.instance.contact && root.instance.contact.email)
                text: qsTr("Contact: <a href=\"mailto:%1\">%1</a>")
                      .arg(String(root.instance.contact ? root.instance.contact.email || "" : "").replace(/[<>"&]/g, ""))
                textFormat: Text.StyledText
                linkColor: Theme.accent
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
                onLinkActivated: (href) => session.openContentLink(href)
            }
            BusyIndicator { visible: root.loading; running: visible }
            ListState {
                Layout.fillWidth: true
                visible: failed
                loading: root.loading
                error: root.error
                onRetry: root.load()
            }

            Heading { text: qsTr("Rules"); visible: root.rules.length > 0 }
            Repeater {
                model: root.rules
                delegate: RowLayout {
                    id: rule
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: Theme.s2
                    Text {
                        Layout.alignment: Qt.AlignTop
                        textFormat: Text.PlainText
                        text: (rule.index + 1) + "."
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.body
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: rule.modelData.text; wrapMode: Text.Wrap
                               color: Theme.label; font.pointSize: Theme.body }
                        Text { Layout.fillWidth: true; visible: !!rule.modelData.hint; textFormat: Text.PlainText; text: rule.modelData.hint || ""
                               wrapMode: Text.Wrap; color: Theme.secondaryLabel; font.pointSize: Theme.caption }
                    }
                }
            }

            Heading {
                text: qsTr("Posts a week")
                visible: root.activity.length > 0
            }
            Repeater {
                model: root.activity
                delegate: RowLayout {
                    id: week
                    required property var modelData
                    Layout.fillWidth: true
                    Text {
                        Layout.preferredWidth: 140
                        textFormat: Text.PlainText
                        text: qsTr("Week of %1").arg(new Date(Number(week.modelData.week) * 1000)
                                                     .toLocaleDateString(Qt.locale(), Locale.ShortFormat))
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.footnote
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("%1 posts · %2 people active · %3 new")
                              .arg(Number(week.modelData.statuses).toLocaleString(Qt.locale(), "f", 0))
                              .arg(Number(week.modelData.logins).toLocaleString(Qt.locale(), "f", 0))
                              .arg(Number(week.modelData.registrations).toLocaleString(Qt.locale(), "f", 0))
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                }
            }

            Heading { text: qsTr("About"); visible: root.about.length > 0 }
            Html { visible: root.about.length > 0; text: root.about }

            Collapsible { title: qsTr("Privacy policy"); body: root.privacy }
            Collapsible { title: qsTr("Terms of service"); body: root.terms }

            Heading {
                text: qsTr("Who it federates with")
                visible: root.peers.length > 0
            }
            Text {
                Layout.fillWidth: true
                visible: root.peers.length > 0
                textFormat: Text.PlainText
                text: qsTr("%1 servers").arg(root.peers.length.toLocaleString(Qt.locale(), "f", 0))
                color: Theme.secondaryLabel
                font.pointSize: Theme.footnote
            }
            TextField {
                id: peerFilter
                Layout.fillWidth: true
                visible: root.peers.length > 8
                Accessible.name: placeholderText
                placeholderText: qsTr("Find a server")
            }
            Text {
                Layout.fillWidth: true
                visible: root.peers.length > 0
                readonly property var shown: root.peers.filter(p => peerFilter.text.length === 0
                                                               || p.indexOf(peerFilter.text.toLowerCase()) >= 0)
                textFormat: Text.PlainText
                text: shown.slice(0, 60).join(", ") + (shown.length > 60 ? " …" : "")
                color: Theme.label
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }

            Heading {
                text: qsTr("Servers it refuses")
                visible: root.blocks.length > 0
            }
            Repeater {
                model: root.blocks
                delegate: ColumnLayout {
                    id: block
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: block.modelData.domain + "  ·  "
                              + (block.modelData.severity === "suspend" ? qsTr("Suspended")
                                 : block.modelData.severity === "silence" ? qsTr("Limited")
                                 : block.modelData.severity)
                        color: Theme.label
                        font.pointSize: Theme.footnote
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!block.modelData.comment
                        textFormat: Text.PlainText
                        text: block.modelData.comment || ""
                        color: Theme.secondaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }
            }
            Item { implicitHeight: Theme.s5 }
        }
    }
}
