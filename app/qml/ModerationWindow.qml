// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G94 — the moderator's desk, for an account whose role allows it: reports
// (take one, mark it handled, reopen, limit or suspend the account
// reported) and accounts (limit, suspend, undo). The admin API needs its
// own permission: "Allow moderation" signs in again asking for it.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Moderation")
    width: 760
    height: 760
    minimumWidth: 480
    minimumHeight: 400
    color: Theme.background

    property var reports: []
    property var accounts: []
    property bool needsPermission: false
    property bool loading: false
    property string reportsError: ""
    property string accountsError: ""
    property bool showResolved: false
    signal openStatus(string id)
    signal openProfile(string id)

    function open() { root.show(); root.raise(); root.requestActivate(); load() }
    function list(d) { return d && typeof d.length === "number" && typeof d !== "string" ? Array.from(d) : [] }
    function call(method, path, body, done) {
        const c = session.api(method, path, body)
        c.finished.connect((ok, d, error) => done(ok, d, error, c.status))
    }
    function load() {
        root.loading = true
        call("GET", "api/v1/admin/reports?limit=100" + (root.showResolved ? "&resolved=true" : ""), null, (ok, d, error, status) => {
            root.loading = false
            root.needsPermission = !ok && (status === 401 || status === 403)
            root.reportsError = ok ? "" : error
            root.reports = ok ? list(d) : []
        })
        call("GET", "api/v1/admin/accounts?limit=100&origin=local", null, (ok, d, error) => {
            root.accountsError = ok ? "" : error
            root.accounts = ok ? list(d) : []
        })
    }
    function act(path, body) { call("POST", path, body || null, (ok, d, error) => { if (ok) load(); else session.toast(error) }) }
    function askToLimit(account, reportId) {
        const path = "api/v1/admin/accounts/" + account.id + "/action"
        const body = reportId ? { type: "silence", report_id: reportId } : { type: "silence" }
        confirm.ask(qsTr("Limit %1?").arg(root.handle(account)),
                    qsTr("Their posts are only shown to people who follow them. You can lift it again."),
                    qsTr("Limit"), () => root.act(path, body))
    }
    function handle(a) { return a && a.account ? "@" + a.account.acct : (a && a.username ? "@" + a.username : "") }

    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s4
            visible: root.needsPermission && !root.loading
            spacing: Theme.s2
            Text { Layout.fillWidth: true; text: qsTr("Moderating needs one more permission")
                   color: Theme.label; font.pointSize: Theme.headline; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Text { Layout.fillWidth: true; color: Theme.secondaryLabel; font.pointSize: Theme.footnote; wrapMode: Text.Wrap
                   text: qsTr("Your sign-in can read and post, not moderate. Allow moderation signs you in again, "
                              + "asking your server for its moderation tools as well.") }
            Button { text: qsTr("Allow Moderation…"); highlighted: true; onClicked: { session.allowModeration(); root.close() } }
        }
        TabBar {
            id: tabs
            visible: !root.needsPermission
            Layout.fillWidth: true
            Layout.margins: Theme.s3
            TabButton { text: qsTr("Reports") }
            TabButton { text: qsTr("Accounts") }
        }
        StackLayout {
            visible: !root.needsPermission
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            // -- Reports -----------------------------------------------------
            ColumnLayout {
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.s4
                    Layout.rightMargin: Theme.s4
                    CheckBox { text: qsTr("Show handled reports"); checked: root.showResolved
                               onToggled: { root.showResolved = checked; root.load() } }
                    Item { Layout.fillWidth: true }
                    Button { text: qsTr("Refresh"); flat: true; onClicked: root.load() }
                }
                ListState {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s4
                    visible: !root.loading && root.reports.length === 0
                    error: root.reportsError
                    empty: qsTr("No reports waiting.")
                    onRetry: root.load()
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.reports
                    spacing: Theme.s2
                    leftMargin: Theme.s4
                    rightMargin: Theme.s4
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        id: report
                        required property var modelData
                        width: ListView.view.width - Theme.s4 * 2
                        implicitHeight: body.implicitHeight + Theme.s3 * 2
                        radius: Theme.radius
                        color: Theme.surfaceRaised
                        border.width: 1
                        border.color: Theme.separator
                        readonly property var target: report.modelData.target_account
                        ColumnLayout {
                            id: body
                            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s3 }
                            spacing: Theme.s1
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: qsTr("%1 about %2").arg(root.handle(report.modelData.account)).arg(root.handle(report.target))
                                    color: Theme.label; font.pointSize: Theme.body; font.weight: Font.DemiBold; elide: Text.ElideRight
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: report.modelData.category === "spam" ? qsTr("Spam")
                                        : report.modelData.category === "legal" ? qsTr("Illegal")
                                        : report.modelData.category === "violation" ? qsTr("Breaks a rule")
                                        : qsTr("Other")
                                    color: Theme.secondaryLabel; font.pointSize: Theme.caption
                                }
                            }
                            Text { Layout.fillWidth: true; visible: text.length > 0; textFormat: Text.PlainText; text: report.modelData.comment || ""
                                   color: Theme.label; font.pointSize: Theme.footnote; wrapMode: Text.Wrap }
                            Text {
                                Layout.fillWidth: true
                                visible: (report.modelData.rules || []).length > 0
                                textFormat: Text.PlainText
                                text: qsTr("Rules: %1").arg((report.modelData.rules || []).map(r => r.text).join("; "))
                                color: Theme.secondaryLabel; font.pointSize: Theme.caption; wrapMode: Text.Wrap
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.s2
                                Repeater {
                                    model: (report.modelData.statuses || []).slice(0, 5)
                                    delegate: Text {
                                        required property var modelData
                                        required property int index
                                        textFormat: Text.PlainText
                                        text: qsTr("Post %1").arg(index + 1)
                                        color: Theme.accent; font.pointSize: Theme.caption
                                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                                        Accessible.role: Accessible.Link
                                        Accessible.name: text
                                        TapHandler { onTapped: root.openStatus(modelData.id) }
                                        KeyboardPress { onPressed: root.openStatus(modelData.id) }
                                    }
                                }
                                Text {
                                    visible: !!report.target
                                    text: qsTr("Their profile")
                                    color: Theme.accent; font.pointSize: Theme.caption
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                    Accessible.role: Accessible.Link
                                    Accessible.name: text
                                    TapHandler { onTapped: root.openProfile(report.target.account ? report.target.account.id : report.target.id) }
                                    KeyboardPress { onPressed: root.openProfile(report.target.account ? report.target.account.id : report.target.id) }
                                }
                            }
                            Text {
                                visible: !!report.modelData.assigned_account
                                textFormat: Text.PlainText
                                text: qsTr("Taken by %1").arg(root.handle(report.modelData.assigned_account))
                                color: Theme.secondaryLabel; font.pointSize: Theme.caption
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.s2
                                Button { visible: !report.modelData.assigned_account && !report.modelData.action_taken
                                         text: qsTr("Take this one"); flat: true
                                         onClicked: root.act("api/v1/admin/reports/" + report.modelData.id + "/assign_to_self") }
                                Button { visible: !report.modelData.action_taken; text: qsTr("Mark handled, no action"); flat: true
                                         onClicked: root.act("api/v1/admin/reports/" + report.modelData.id + "/resolve") }
                                Button { visible: report.modelData.action_taken; text: qsTr("Reopen"); flat: true
                                         onClicked: root.act("api/v1/admin/reports/" + report.modelData.id + "/reopen") }
                                Button { visible: !report.modelData.action_taken && !!report.target; text: qsTr("Limit")
                                         onClicked: root.askToLimit(report.target, report.modelData.id) }
                                Button { visible: !report.modelData.action_taken && !!report.target; text: qsTr("Suspend")
                                         onClicked: suspendConfirm.ask(report.target, report.modelData.id) }
                            }
                        }
                    }
                }
            }

            // -- Accounts ----------------------------------------------------
            ColumnLayout {
                spacing: 0
                TextField { id: accountFilter; Layout.fillWidth: true; Layout.margins: Theme.s4
                            Accessible.name: placeholderText
                            placeholderText: qsTr("Find an account") }
                ListState {
                    Layout.fillWidth: true
                    Layout.margins: Theme.s4
                    visible: !root.loading && failed
                    error: root.accountsError
                    onRetry: root.load()
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.vertical: ScrollBar {}
                    leftMargin: Theme.s4
                    rightMargin: Theme.s4
                    model: root.accounts.filter(a => accountFilter.text.length === 0
                                                     || (a.username || "").toLowerCase().indexOf(accountFilter.text.toLowerCase()) >= 0)
                    delegate: RowLayout {
                        id: person
                        required property var modelData
                        width: ListView.view.width - Theme.s4 * 2
                        height: 44
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: "@" + person.modelData.username + (person.modelData.domain ? "@" + person.modelData.domain : "")
                               color: Theme.label; font.pointSize: Theme.body; elide: Text.ElideRight }
                        Text { visible: person.modelData.silenced || person.modelData.suspended
                               textFormat: Text.PlainText
                               text: person.modelData.suspended ? qsTr("Suspended") : qsTr("Limited")
                               color: Theme.destructive; font.pointSize: Theme.caption }
                        Button { text: person.modelData.silenced ? qsTr("Unlimit") : qsTr("Limit"); flat: true
                                 onClicked: person.modelData.silenced
                                     ? root.act("api/v1/admin/accounts/" + person.modelData.id + "/unsilence")
                                     : root.askToLimit(person.modelData, "") }
                        Button { text: person.modelData.suspended ? qsTr("Unsuspend") : qsTr("Suspend"); flat: true
                                 onClicked: person.modelData.suspended
                                     ? root.act("api/v1/admin/accounts/" + person.modelData.id + "/unsuspend")
                                     : suspendConfirm.ask(person.modelData, "") }
                    }
                }
            }
        }
        BusyIndicator { visible: root.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
    }

    ConfirmDialog { id: confirm }
    Dialog {
        id: suspendConfirm
        property var target: null
        property string reportId: ""
        function ask(account, reportId) { suspendConfirm.target = account; suspendConfirm.reportId = reportId; open() }
        anchors.centerIn: parent
        width: Math.min(400, root.width - Theme.s6)
        modal: true
        title: qsTr("Suspend %1?").arg(Theme.plain(root.handle(target)))
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: root.act("api/v1/admin/accounts/" + target.id + "/action",
                             reportId ? { type: "suspend", report_id: reportId } : { type: "suspend" })
        Text { text: qsTr("Their posts and profile stop being shown, here and to the servers that follow them.")
               color: Theme.label; font.pointSize: Theme.footnote; wrapMode: Text.Wrap; width: suspendConfirm.availableWidth }
    }
}
