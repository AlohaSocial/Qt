// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// G97 — Rewrite: the post's text sent, when asked, to the person's own
// Nextcloud Assistant to proofread, rephrase, simplify or change its tone.
// The answer is shown beside the original; nothing changes until "Use this".
Popup {
    id: root
    readonly property var nc: session.nextcloud
    property string original: ""
    property string result: ""
    property int pending: 0
    signal accepted(string text)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, (parent ? parent.width : 520) - Theme.s5)
    padding: Theme.s4

    function openWith(text) {
        root.original = text
        root.result = ""
        root.pending = 0
        root.open()
    }
    function ask(type, extra) {
        root.result = ""
        root.pending = root.nc.runAssistant(type, root.original, extra || ({}))
    }

    Connections {
        target: root.nc
        function onAssistantFinished(request, ok, text, error) {
            if (request !== root.pending) return
            root.pending = 0
            if (ok) root.result = text
            else session.toast(error)
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s3
        Text { text: qsTr("Rewrite"); color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.s2
            enabled: root.pending === 0 && root.original.trim().length > 0
            Button { visible: root.nc.assistantCan("core:text2text:proofread"); text: qsTr("Proofread")
                     onClicked: root.ask("core:text2text:proofread") }
            Button { visible: root.nc.assistantCan("core:text2text:reformulation"); text: qsTr("Rephrase")
                     onClicked: root.ask("core:text2text:reformulation") }
            Button { visible: root.nc.assistantCan("core:text2text:simplification"); text: qsTr("Simplify")
                     onClicked: root.ask("core:text2text:simplification") }
            Repeater {
                model: root.nc.assistantCan("core:text2text:changetone") ? root.nc.toneChoices : []
                delegate: Button {
                    required property var modelData
                    text: Theme.plain(modelData.name)
                    onClicked: root.ask("core:text2text:changetone", { tone: modelData.value })
                }
            }
        }
        BusyIndicator { visible: root.pending > 0; running: visible; Layout.alignment: Qt.AlignHCenter }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 180
            visible: root.result.length > 0
            TextArea {
                text: root.result
                wrapMode: TextEdit.Wrap
                onTextChanged: root.result = text
                Accessible.name: qsTr("Suggested text")
            }
        }
        Text {
            Layout.fillWidth: true
            visible: root.result.length > 0
            text: qsTr("Written by your Nextcloud Assistant — check it before you post.")
            color: Theme.secondaryLabel
            font.pointSize: Theme.caption
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Cancel"); flat: true; onClicked: root.close() }
            Button {
                text: qsTr("Use this")
                highlighted: true
                enabled: root.result.trim().length > 0
                onClicked: { root.accepted(root.result); root.close() }
            }
        }
    }
}
