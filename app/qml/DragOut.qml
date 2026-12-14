// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// G110 — drags a link out of the window: a post's address from its time,
// a picture's or video's from its tile. Browsers, editors, chat apps and file
// managers all take a URL (Finder and Files make a link or download it).
// Laid over what it drags; clicks pass through.
Item {
    id: root
    property string url: ""
    property string title: ""
    readonly property bool dragging: handler.active

    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.CopyAction | Qt.LinkAction
    // uri-list lines end in CR LF. Built from char codes: qmlcachegen
    // writes escaped line breaks into its C++ unescaped.
    readonly property string crlf: String.fromCharCode(13, 10)
    Drag.mimeData: ({ "text/uri-list": root.url + root.crlf, "text/plain": root.url,
                      "text/x-moz-url": root.url + String.fromCharCode(10) + (root.title || root.url) })
    Drag.active: handler.active && root.url.length > 0

    DragHandler {
        id: handler
        target: null
        enabled: root.url.length > 0
        // The list scrolls with the wheel; a drag that starts here is a
        // drag of the link, not a flick.
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        acceptedButtons: Qt.LeftButton
    }
}
