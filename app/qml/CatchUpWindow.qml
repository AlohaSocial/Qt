// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ListKeys.js" as ListKeys

// G27 — Catch up: what arrived in My Feed since you last read it, by
// person and by kind, newest first or by how much people talked about it.
ApplicationWindow {
    id: root
    // G108 — right-to-left languages (and `-reverse`) mirror the layout.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    title: qsTr("Catch Up")
    width: 560
    height: 800
    minimumWidth: 380
    minimumHeight: 360
    color: Theme.background
    visible: true

    property string sort: "newest"
    property string person: ""
    property string kind: ""
    property var summary: ({ total: 0, shown: 0, people: [] })
    signal mediaRequested(var attachments, int index, string author)

    function rebuild() { root.summary = session.catchUp(root.sort, root.person, root.kind) }
    Component.onCompleted: rebuild()
    onClosing: Qt.callLater(root.destroy)
    // It is about the account that was showing.
    Connections {
        target: session
        function onLeavingAccount() { root.close() }
    }
    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }

    component Chip: Rectangle {
        id: chip
        property string label
        property bool selected
        signal picked()
        implicitWidth: chipText.implicitWidth + Theme.s3 * 2
        implicitHeight: 26
        radius: 13
        color: chip.selected ? Theme.accentMuted : (chipHover.hovered ? Theme.surfaceRaised : "transparent")
        border.width: chip.selected ? 0 : 1
        border.color: Theme.separator
        Accessible.role: Accessible.RadioButton
        Accessible.name: chip.label
        Accessible.checked: chip.selected
        Text { id: chipText; anchors.centerIn: parent; textFormat: Text.PlainText; text: chip.label
               color: chip.selected ? Theme.accent : Theme.secondaryLabel; font.pointSize: Theme.caption }
        HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: chip.picked() }
        KeyboardPress { onPressed: chip.picked() }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.s4
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.summary.onHome === false
                      ? qsTr("Switch My Feed to your own feed to catch up on it.")
                      : root.summary.total === 0 ? qsTr("You're caught up.")
                      : qsTr("%n post(s) arrived since you last read", "", root.summary.total)
                color: Theme.label
                font.pointSize: Theme.headline
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            RowLayout {
                visible: root.summary.total > 0
                spacing: Theme.s2
                Text { text: qsTr("Sort"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                ComboBox {
                    readonly property var keys: ["newest", "replies", "boosts"]
                    model: [qsTr("Newest"), qsTr("Most replies"), qsTr("Most boosts")]
                    currentIndex: keys.indexOf(root.sort)
                    onActivated: (index) => { root.sort = keys[index]; root.rebuild() }
                    Accessible.name: qsTr("Sort")
                }
            }
            Flow {
                Layout.fillWidth: true
                visible: root.summary.total > 0
                spacing: Theme.s1
                Repeater {
                    model: [{ key: "", label: qsTr("Everything") }, { key: "text", label: qsTr("Text") },
                            { key: "photo", label: qsTr("Photos") }, { key: "video", label: qsTr("Videos") },
                            { key: "link", label: qsTr("Links") }]
                    delegate: Chip {
                        required property var modelData
                        label: modelData.label
                        selected: root.kind === modelData.key
                        onPicked: { root.kind = modelData.key; root.rebuild() }
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                visible: root.summary.total > 0
                spacing: Theme.s1
                Chip { label: qsTr("Everyone"); selected: root.person === ""
                       onPicked: { root.person = ""; root.rebuild() } }
                Repeater {
                    model: (root.summary.people || []).slice(0, 12)
                    delegate: Chip {
                        required property var modelData
                        label: modelData.name + "  " + modelData.count
                        selected: root.person === modelData.id
                        onPicked: { root.person = modelData.id; root.rebuild() }
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
        ListView {
            id: list
            focus: true
            // G02 — J/K, O, L, B, R, D: the same keys in every list of posts.
            activeFocusOnTab: true
            currentIndex: -1
            Keys.onPressed: (event) => { if (ListKeys.handle(list, event, session)) event.accepted = true }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: session.catchUpModel
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: StatusRow {
                onOpenRequested: (id) => session.openInNewWindow(id)
                onMediaRequested: (a, i, who) => root.mediaRequested(a, i, who)
            }
        }
    }
}
