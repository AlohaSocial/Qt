// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 05 §12 — the break reminder. A calm screen over the whole window's content
// once the person has used the app for their chosen limit without a break.
// Friendly rather than alarming: no warning sign, no destructive colour, and
// one ordinary prominent button, because carrying on is the only action.
//
// The wording is the shared contract's, identical on every client. The
// minutes are the configured limit, plural-aware through %n.
FocusScope {
    id: root

    /// The clock that decides when this shows — session.breakReminder.
    /// `var` because BreakReminderClock reaches QML as a property of the
    /// session context object, not as a registered type, so there is no
    /// type to name here yet (ReportSheet's controller is held the same way).
    required property var clock

    readonly property string titleText: qsTr("Time for a break?")
    readonly property string bodyText:
        //: The break reminder's body. %n is the person's chosen limit in minutes.
        qsTr("You have been scrolling for %n minutes. Maybe stretch, look away "
             + "from the screen for a moment, or come back later.", "",
             root.clock.limitMinutes)

    opacity: root.clock.showing ? 1 : 0
    visible: opacity > 0
    enabled: root.clock.showing

    // A plain fade and nothing else; none at all under Reduce Motion.
    Behavior on opacity {
        enabled: !Theme.reduceMotion
        NumberAnimation { duration: Theme.med }
    }

    Accessible.role: Accessible.Dialog
    Accessible.name: root.titleText
    Accessible.description: root.bodyText

    Connections {
        target: root.clock
        function onShowingChanged() {
            if (root.clock.showing) {
                keepScrolling.forceActiveFocus()
            }
        }
    }
    // A reminder that was due when the app quit is due again on a relaunch
    // within ten minutes, and is already showing before this file loads.
    Component.onCompleted: {
        if (root.clock.showing) {
            keepScrolling.forceActiveFocus()
        }
    }

    // Covers the content so the timeline cannot be scrolled behind it, and
    // swallows pointer input so a click lands nowhere underneath.
    Rectangle {
        anchors.fill: parent
        color: Theme.background
        opacity: 0.96
    }
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (wheel) => { wheel.accepted = true }
    }

    // Escape dismisses, like every other screen here — 12 §3. Main.qml's own
    // Escape shortcut steps aside while this shows, or neither would fire.
    Shortcut {
        sequence: "Esc"
        enabled: root.clock.showing
        onActivated: root.clock.dismiss()
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(440, root.width - Theme.s5 * 2)
        height: column.implicitHeight + Theme.s6 * 2
        radius: Theme.radius * 2
        color: Theme.surfaceRaised
        border.color: Theme.separator
        border.width: 1

        ColumnLayout {
            id: column
            anchors {
                left: parent.left; right: parent.right
                verticalCenter: parent.verticalCenter
                leftMargin: Theme.s6; rightMargin: Theme.s6
            }
            spacing: Theme.s4

            // A soft leaf, in the accent's muted tint: something to rest the
            // eye on, not a symbol to decode. Decorative only.
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 56
                implicitHeight: 56
                radius: 28
                color: Theme.accentMuted
                Accessible.ignored: true

                // Tips top and bottom, a vein down the middle, a short stem,
                // leaning a little.
                Item {
                    anchors.centerIn: parent
                    width: 22
                    height: 22
                    rotation: 20

                    Rectangle {
                        anchors.fill: parent
                        rotation: -45
                        color: Theme.accent
                        topLeftRadius: 22
                        bottomRightRadius: 22
                        topRightRadius: 1
                        bottomLeftRadius: 1
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 1.5
                        height: 20
                        radius: 1
                        color: Theme.accentMuted
                    }
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: parent.height / 2 + 13
                        width: 2
                        height: 6
                        radius: 1
                        color: Theme.accent
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.titleText
                color: Theme.label
                font.pointSize: Theme.title1
                font.weight: Font.Bold
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.bodyText
                color: Theme.secondaryLabel
                font.pointSize: Theme.body
                lineHeight: 1.15
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }

            Button {
                id: keepScrolling
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: Theme.s2
                text: qsTr("Keep scrolling")
                // The platform's normal prominent button — the only action,
                // and not a destructive one.
                highlighted: true
                focus: true
                Accessible.name: text
                onClicked: root.clock.dismiss()
                Keys.onReturnPressed: root.clock.dismiss()
                Keys.onEnterPressed: root.clock.dismiss()
                // Tab stays inside the reminder rather than wandering into
                // the content it covers.
                Keys.onTabPressed: (event) => { event.accepted = true }
                Keys.onBacktabPressed: (event) => { event.accepted = true }
            }
        }
    }
}
