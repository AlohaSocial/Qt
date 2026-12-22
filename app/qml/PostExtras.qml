// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Under a post on Nextcloud Social: who is in the picture and where it was
// taken. Each opens what it names.
Flow {
    id: root
    /// TimelineModel's `social`.
    required property var social
    readonly property var people: root.social.tagged_people || []
    readonly property var place: root.social.place || null
    spacing: Theme.s3

    component Named: Row {
        id: named
        property alias icon: glyph.name
        property alias fallback: glyph.fallback
        property string text: ""
        property string does: ""
        signal activated()
        spacing: Theme.s1
        activeFocusOnTab: true
        Accessible.role: Accessible.Link
        Accessible.name: named.text
        Accessible.description: named.does
        Accessible.onPressAction: named.activated()
        Keys.onReturnPressed: named.activated()
        Keys.onSpacePressed: named.activated()
        Icon {
            id: glyph
            anchors.verticalCenter: parent.verticalCenter
            size: 13
            color: Theme.tertiaryLabel
        }
        Text {
            text: named.text
            textFormat: Text.PlainText
            color: hover.hovered ? Theme.accent : Theme.secondaryLabel
            font.pointSize: Theme.caption
            font.underline: named.activeFocus
            elide: Text.ElideRight
            width: Math.min(implicitWidth, root.width - 24)
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: named.activated() }
    }

    Named {
        visible: !!root.place && !!root.place.name
        icon: "globe"
        fallback: "◍"
        text: !visible ? "" : root.place.country ? root.place.name + ", " + root.place.country : root.place.name
        does: qsTr("Shows the public posts made here")
        onActivated: session.pages.openPlace(root.place)
    }
    Named {
        id: who
        visible: root.people.length > 0
        icon: "people"
        fallback: "☺"
        text: {
            const names = root.people.map((p) => p.display_name || p.username || p.acct)
            return names.length > 2 ? qsTr("With %1 and %n other(s)", "", names.length - 1).arg(names[0])
                                    : qsTr("With %1").arg(names.join(", "))
        }
        does: qsTr("Opens their profile")
        onActivated: {
            if (root.people.length === 1) session.openProfile(root.people[0].id)
            else menu.popup(who, 0, who.height)
        }
        Menu {
            id: menu
            Instantiator {
                model: root.people
                delegate: MenuItem {
                    required property var modelData
                    text: Theme.plain("@" + modelData.acct)
                    onTriggered: session.openProfile(modelData.id)
                }
                onObjectAdded: (index, object) => menu.insertItem(index, object as MenuItem)
                onObjectRemoved: (index, object) => menu.removeItem(object as MenuItem)
            }
        }
    }
}
