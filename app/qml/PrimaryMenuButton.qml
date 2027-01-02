// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// 05 §2, §9 — GNOME apps have no menu bar; a main menu button in the header
// bar carries it. Built from the same table as the menu bar (05 §9), one
// submenu per menu, with the same ids, shortcuts and enabled states, so the
// two cannot drift.
ToolButton {
    id: root
    /// The menu table (appMenu): menus, entries(name), isEnabled(id),
    /// trigger(id), revision.
    required property var actions

    visible: Theme.primaryMenu
    focusPolicy: Qt.TabFocus
    Accessible.name: qsTr("Main Menu")
    ToolTip.visible: root.hovered
    ToolTip.delay: 800
    ToolTip.text: qsTr("Main Menu")
    onClicked: menu.opened ? menu.close() : menu.popup(root, 0, root.height)

    // open-menu-symbolic: three bars.
    contentItem: Item {
        implicitWidth: 16
        implicitHeight: 16
        Shape {
            anchors.centerIn: parent
            width: 12
            height: 10
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.label
                strokeWidth: 1.4
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathSvg { path: "M 0 1 L 12 1 M 0 5 L 12 5 M 0 9 L 12 9" }
            }
        }
    }

    Menu {
        id: menu
        objectName: "primaryMenuPopup"
        Component { id: submenuComponent; Menu {} }
        Component { id: separatorComponent; MenuSeparator {} }
        Component {
            id: actionComponent
            Action {
                id: entry
                property string actionId: ""
                enabled: root.actions.revision >= 0 && root.actions.isEnabled(entry.actionId)
                onTriggered: root.actions.trigger(entry.actionId)
            }
        }
        Component.onCompleted: {
            // Elsewhere the menu bar has the items, and their shortcuts.
            if (!Theme.primaryMenu) return
            for (const name of root.actions.menus) {
                // Keep the actual Qt Quick Controls style object, as Main.qml
                // does for the menu bar. Qt 6.8 can return null from an `as Menu`
                // cast of a dynamically created custom-style menu.
                const submenu = submenuComponent.createObject(menu, { title: root.actions.menuTitle(name) })
                for (const item of root.actions.entries(name)) {
                    if (item.separator) {
                        submenu.addItem(separatorComponent.createObject(null))
                    }
                    submenu.addAction(actionComponent.createObject(submenu, {
                        actionId: item.id, text: item.title, shortcut: item.shortcut }))
                }
                menu.addMenu(submenu)
            }
        }
    }
}
