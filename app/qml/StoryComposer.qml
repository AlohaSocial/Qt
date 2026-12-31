// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Aloha.Media

// 06 §6, G55 — a story of one's own: a picture (moved and zoomed into the
// story's 9:16, with stickers), a video as it is, or a few words on a
// coloured ground. What is drawn here is grabbed at story size and uploaded
// as a picture, so everybody sees what the preview shows.
Dialog {
    id: root

    readonly property var stories: session.stories
    readonly property size canvasSize: Qt.size(1080, 1920)
    readonly property int textLimit: 280
    readonly property int stickerLimit: 60
    readonly property int captionLimit: 500
    /// Six grounds, as in the Apple app; the first is the person's accent.
    readonly property var grounds: [
        [Theme.accent, Qt.darker(Theme.accent, 1.6)], ["#fa7340", "#db388c"], ["#2987ed", "#1abfb3"],
        ["#3da85c", "#0d543d"], ["#8c4dd9", "#403399"], ["#404047", "#000000"]]

    /// "media" or "text".
    property string kind: "media"
    property url file
    readonly property bool hasFile: root.file.toString().length > 0
    readonly property bool isVideo: /\.(mp4|mov|webm|m4v)$/i.test(root.file.toString())
    /// A picture this computer can't open: it is shared as the file it is.
    readonly property bool asItIs: root.hasFile && !root.isVideo && picture.status === Image.Error
    readonly property bool drawable: root.hasFile && !root.isVideo && picture.status === Image.Ready
    property int ground: 0
    property real zoom: 1
    /// The picture's middle, away from the canvas's middle.
    property point offset: Qt.point(0, 0)
    property int selected: -1
    property string problem: ""
    /// Drawing the final picture: nothing of the editor may be in it.
    property bool drawing: false
    readonly property bool busy: root.drawing || root.stories.posting
    readonly property bool canShare: !root.busy
        && (root.kind === "text" ? words.text.trim().length > 0
                                 : root.isVideo || root.drawable || root.asItIs)

    function begin(startFile) {
        root.kind = "media"
        root.problem = ""
        words.clear()
        caption.clear()
        description.clear()
        root.take(startFile ?? "")
        root.open()
    }
    function take(url) {
        root.file = url
        root.zoom = 1
        root.offset = Qt.point(0, 0)
        root.selected = -1
        root.problem = ""
        stickers.clear()
    }
    function addSticker(label, emoji) {
        stickers.append({ label: label, emoji: emoji, px: 0.5, py: 0.5 })
        root.selected = stickers.count - 1
    }
    function removeSticker(index) {
        root.selected = -1
        stickers.remove(index)
    }
    function placeSticker(index, x, y) {
        stickers.setProperty(index, "px", Math.min(0.95, Math.max(0.05, x)))
        stickers.setProperty(index, "py", Math.min(0.95, Math.max(0.05, y)))
    }
    /// Keeps the frame covered, and a picture smaller than it in the middle.
    function moveTo(x, y) {
        const limitX = Math.max(0, (picture.width - canvas.width) / 2)
        const limitY = Math.max(0, (picture.height - canvas.height) / 2)
        root.offset = Qt.point(Math.min(limitX, Math.max(-limitX, x)),
                               Math.min(limitY, Math.max(-limitY, y)))
    }
    function zoomTo(value) {
        root.zoom = Math.min(4, Math.max(picture.whole, value))
        root.moveTo(root.offset.x, root.offset.y)
    }
    function share() {
        if (!root.canShare) {
            return
        }
        root.problem = ""
        const text = root.kind === "text"
        if (!text && (root.isVideo || root.asItIs)) {
            // Shown for as long as it runs, within the server's 3 to 30 s.
            const seconds = root.isVideo && video.duration > 0 ? Math.ceil(video.duration) : 15
            root.stories.post(root.file, caption.text.trim(), root.isVideo ? seconds : shownFor.value,
                              description.text.trim())
            return
        }
        root.drawing = true
        const started = canvas.grabToImage((result) => {
            root.drawing = false
            root.stories.postPicture(result.image, text ? "" : caption.text.trim(), shownFor.value,
                                     text ? words.text.trim() : description.text.trim())
        }, root.canvasSize)
        if (!started) {
            root.drawing = false
            root.problem = qsTr("The picture couldn't be made.")
        }
    }

    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.round((parent.height - height) / 2)
    width: Math.min(parent.width - Theme.s5, 680)
    height: Math.min(parent.height - Theme.s5, 640)
    modal: true
    // A click beside it must not lose what was made.
    closePolicy: root.busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    title: qsTr("New short")

    ListModel { id: stickers }

    Connections {
        target: root.stories
        enabled: root.opened
        function onPosted(up) { if (up) root.close() }
        function onMessage(text) { root.problem = text }
    }

    contentItem: RowLayout {
        spacing: Theme.s4

        // The story itself, at its real size, shown smaller.
        Item {
            id: frame
            Layout.fillHeight: true
            Layout.preferredWidth: height * root.canvasSize.width / root.canvasSize.height
            Layout.maximumWidth: root.availableWidth / 2
            readonly property real shrink: Math.min(width / root.canvasSize.width,
                                                    height / root.canvasSize.height)
            clip: true

            Rectangle {
                id: canvas
                width: root.canvasSize.width
                height: root.canvasSize.height
                scale: frame.shrink
                transformOrigin: Item.TopLeft
                clip: true
                visible: root.kind === "text" || root.hasFile
                color: "black"

                // -- a picture or a video
                Item {
                    anchors.fill: parent
                    visible: root.kind === "media"
                    Image {
                        id: picture
                        /// Fills the story when zoom is 1; `whole` shows all of it.
                        readonly property real fill: Math.max(canvas.width / Math.max(1, implicitWidth),
                                                              canvas.height / Math.max(1, implicitHeight))
                        readonly property real whole: Math.min(canvas.width / Math.max(1, implicitWidth),
                                                               canvas.height / Math.max(1, implicitHeight)) / fill
                        source: root.isVideo ? "" : root.file
                        // Sharp up to twofold, without holding a whole raw photograph.
                        sourceSize: Qt.size(2160, 3840)
                        autoTransform: true
                        asynchronous: true
                        cache: false
                        width: implicitWidth * fill * root.zoom
                        height: implicitHeight * fill * root.zoom
                        x: (canvas.width - width) / 2 + root.offset.x
                        y: (canvas.height - height) / 2 + root.offset.y
                        Accessible.ignored: true
                    }
                    MpvPlayer {
                        id: video
                        anchors.fill: parent
                        visible: root.isVideo
                        source: root.opened && root.isVideo ? root.file.toString() : ""
                        loop: true
                        muted: true
                        onReadyChanged: if (ready && visible) play()
                    }
                    Item {
                        id: mover
                        anchors.fill: parent
                        enabled: root.drawable && !root.busy
                        activeFocusOnTab: enabled
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("Your picture. Arrow keys move it, plus and minus zoom.")
                        Keys.onPressed: (event) => {
                            const step = 40
                            if (event.key === Qt.Key_Left) root.moveTo(root.offset.x - step, root.offset.y)
                            else if (event.key === Qt.Key_Right) root.moveTo(root.offset.x + step, root.offset.y)
                            else if (event.key === Qt.Key_Up) root.moveTo(root.offset.x, root.offset.y - step)
                            else if (event.key === Qt.Key_Down) root.moveTo(root.offset.x, root.offset.y + step)
                            else if (event.key === Qt.Key_Plus) root.zoomTo(root.zoom + 0.1)
                            else if (event.key === Qt.Key_Minus) root.zoomTo(root.zoom - 0.1)
                            else return
                            event.accepted = true
                        }
                        TapHandler { onTapped: { root.selected = -1; mover.forceActiveFocus() } }
                        DragHandler {
                            target: null
                            property point from
                            onActiveChanged: if (active) from = root.offset
                            onActiveTranslationChanged: if (active) {
                                root.moveTo(from.x + activeTranslation.x / frame.shrink,
                                            from.y + activeTranslation.y / frame.shrink)
                            }
                            cursorShape: Qt.ClosedHandCursor
                        }
                        WheelHandler { onWheel: (event) => root.zoomTo(root.zoom + event.angleDelta.y / 1200) }
                        PinchHandler {
                            target: null
                            onScaleChanged: (delta) => root.zoomTo(root.zoom * delta)
                        }
                        Rectangle {
                            anchors.fill: parent
                            visible: mover.activeFocus && !root.drawing
                            color: "transparent"
                            border { width: 8; color: Theme.accent }
                        }
                    }
                    Repeater {
                        model: stickers
                        delegate: Item {
                            id: sticker
                            required property int index
                            required property string label
                            required property bool emoji
                            required property real px
                            required property real py
                            width: stickerText.width + (emoji ? 0 : 56)
                            height: stickerText.height + (emoji ? 0 : 28)
                            x: px * canvas.width - width / 2
                            y: py * canvas.height - height / 2
                            enabled: !root.busy
                            activeFocusOnTab: true
                            onActiveFocusChanged: if (activeFocus) root.selected = index
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Sticker %1").arg(label)
                            Accessible.description: qsTr("Arrow keys move it, Delete removes it.")
                            Rectangle {
                                anchors.fill: parent
                                visible: !sticker.emoji
                                radius: height / 2
                                color: Qt.rgba(0, 0, 0, 0.55)
                            }
                            Text {
                                id: stickerText
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, canvas.width * 0.8)
                                text: sticker.label
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignHCenter
                                color: "white"
                                font { pixelSize: sticker.emoji ? 160 : 64; bold: !sticker.emoji }
                            }
                            Rectangle {
                                anchors { fill: parent; margins: -12 }
                                visible: root.selected === sticker.index && !root.drawing
                                color: "transparent"
                                radius: 20
                                border { width: 6; color: "white" }
                            }
                            TapHandler { onTapped: sticker.forceActiveFocus() }
                            DragHandler {
                                target: null
                                property point from
                                onActiveChanged: if (active) {
                                    from = Qt.point(sticker.px, sticker.py)
                                    sticker.forceActiveFocus()
                                }
                                onActiveTranslationChanged: if (active) {
                                    root.placeSticker(sticker.index,
                                                      from.x + activeTranslation.x / frame.shrink / canvas.width,
                                                      from.y + activeTranslation.y / frame.shrink / canvas.height)
                                }
                            }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            Keys.onPressed: (event) => {
                                const step = 0.02
                                if (event.key === Qt.Key_Left) root.placeSticker(index, px - step, py)
                                else if (event.key === Qt.Key_Right) root.placeSticker(index, px + step, py)
                                else if (event.key === Qt.Key_Up) root.placeSticker(index, px, py - step)
                                else if (event.key === Qt.Key_Down) root.placeSticker(index, px, py + step)
                                else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) root.removeSticker(index)
                                else return
                                event.accepted = true
                            }
                        }
                    }
                }

                // -- a few words
                Rectangle {
                    anchors.fill: parent
                    visible: root.kind === "text"
                    gradient: Gradient {
                        GradientStop { position: 0; color: root.grounds[root.ground][0] }
                        GradientStop { position: 1; color: root.grounds[root.ground][1] }
                    }
                    Text {
                        anchors { fill: parent; margins: 96 }
                        text: words.text.trim().length > 0 ? words.text.trim() : qsTr("Your words here")
                        textFormat: Text.PlainText
                        opacity: words.text.trim().length > 0 ? 1 : 0.6
                        color: "white"
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        // Fewer words are set larger.
                        fontSizeMode: Text.Fit
                        minimumPixelSize: 24
                        font {
                            bold: true
                            pixelSize: words.length < 40 ? 96 : words.length < 100 ? 72 : words.length < 180 ? 56 : 44
                        }
                    }
                }
            }

            // Nothing chosen yet: the empty story is the button.
            AbstractButton {
                anchors.fill: parent
                visible: root.kind === "media" && !root.hasFile
                onClicked: chooser.open()
                text: qsTr("Choose a photo or video")
                Accessible.name: text
                background: Rectangle {
                    color: Theme.surfaceRaised
                    radius: Theme.radius
                    border.width: parent.visualFocus ? 2 : 1
                    border.color: parent.visualFocus ? Theme.accent : Theme.separator
                }
                contentItem: Item {
                    Column {
                        anchors.centerIn: parent
                        width: parent.width - Theme.s4 * 2
                        spacing: Theme.s2
                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: "image"; fallback: "▣"; size: 32; color: Theme.tertiaryLabel
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Choose a photo or video")
                            color: Theme.secondaryLabel
                            font.pointSize: Theme.footnote
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
            Text {
                anchors { fill: parent; margins: Theme.s3 }
                visible: root.kind === "media" && root.asItIs
                text: qsTr("This picture can't be shown here. It is shared as it is.")
                color: "white"
                font.pointSize: Theme.footnote
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            DropArea {
                anchors.fill: parent
                enabled: !root.busy
                keys: ["text/uri-list"]
                onDropped: (drop) => {
                    if (drop.urls.length > 0) {
                        root.kind = "media"
                        root.take(drop.urls[0])
                        drop.accept()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.s3

            RowLayout {
                spacing: Theme.s1
                enabled: !root.busy
                Button {
                    text: qsTr("Photo or video"); flat: true; checkable: true; autoExclusive: true
                    checked: root.kind === "media"; onClicked: root.kind = "media"
                }
                Button {
                    text: qsTr("Text"); flat: true; checkable: true; autoExclusive: true
                    checked: root.kind === "text"
                    onClicked: { root.kind = "text"; words.forceActiveFocus() }
                }
            }

            // In a small window what doesn't fit scrolls; Share stays.
            ScrollView {
                id: controls
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: controls.availableWidth
                    spacing: Theme.s3

                // -- a few words
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.kind === "text"
                    enabled: !root.busy
                    spacing: Theme.s2
                    TextArea {
                        id: words
                        Layout.fillWidth: true
                        Layout.preferredHeight: 130
                        placeholderText: qsTr("Say something…")
                        verticalAlignment: TextEdit.AlignTop
                        wrapMode: TextEdit.Wrap
                        onTextChanged: if (length > root.textLimit) remove(root.textLimit, length)
                        Accessible.name: qsTr("Text of the short")
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: words.length + "/" + root.textLimit
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                    }
                    Row {
                        spacing: Theme.s2
                        Repeater {
                            model: root.grounds
                            delegate: AbstractButton {
                                id: groundButton
                                required property int index
                                required property var modelData
                                width: 28; height: 28
                                checkable: true
                                autoExclusive: true
                                checked: root.ground === index
                                onClicked: root.ground = index
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: qsTr("Background %1").arg(index + 1)
                                Accessible.checked: checked
                                background: Rectangle {
                                    radius: 14
                                    gradient: Gradient {
                                        GradientStop { position: 0; color: groundButton.modelData[0] }
                                        GradientStop { position: 1; color: groundButton.modelData[1] }
                                    }
                                    border.width: groundButton.checked ? 2 : 0
                                    border.color: Theme.label
                                    Rectangle {
                                        anchors { fill: parent; margins: -3 }
                                        visible: groundButton.visualFocus
                                        radius: 17; color: "transparent"
                                        border { width: 2; color: Theme.accent }
                                    }
                                }
                            }
                        }
                    }
                }

                // -- a picture: its place, and stickers on it
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.kind === "media" && root.drawable
                    enabled: !root.busy
                    spacing: Theme.s2
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: qsTr("Zoom"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                        Slider {
                            Layout.fillWidth: true
                            from: picture.whole
                            to: 4
                            value: root.zoom
                            onMoved: root.zoomTo(value)
                            Accessible.name: qsTr("Zoom")
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        Repeater {
                            model: ["😂", "😍", "🔥", "🎉", "👍", "❤️", "😮", "✨"]
                            delegate: ToolButton {
                                required property string modelData
                                text: modelData
                                font.pixelSize: 20
                                onClicked: root.addSticker(modelData, true)
                                Accessible.name: qsTr("Add %1 sticker").arg(modelData)
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: stickerField
                            Layout.fillWidth: true
                            placeholderText: qsTr("Text sticker")
                            maximumLength: root.stickerLimit
                            onAccepted: addText.clicked()
                            Accessible.name: qsTr("Text sticker")
                        }
                        Button {
                            id: addText
                            text: qsTr("Add")
                            flat: true
                            enabled: stickerField.text.trim().length > 0
                            onClicked: if (stickerField.text.trim().length > 0) {
                                root.addSticker(stickerField.text.trim(), false)
                                stickerField.clear()
                            }
                        }
                        ToolButton {
                            enabled: root.selected >= 0 && root.selected < stickers.count
                            text: "✕"
                            contentItem: Icon { name: "trash"; fallback: "✕"; size: 16
                                                color: parent.enabled ? Theme.label : Theme.tertiaryLabel }
                            onClicked: root.removeSticker(root.selected)
                            Accessible.name: qsTr("Remove the selected sticker")
                            ToolTip.text: Accessible.name
                            ToolTip.visible: hovered
                            ToolTip.delay: 800
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Drag the picture or a sticker to place it.")
                        color: Theme.tertiaryLabel
                        font.pointSize: Theme.caption
                        wrapMode: Text.Wrap
                    }
                }

                // -- what goes with a picture or a video
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.kind === "media" && root.hasFile
                    enabled: !root.busy
                    spacing: Theme.s2
                    TextArea {
                        id: caption
                        Layout.fillWidth: true
                        placeholderText: qsTr("A caption (optional)")
                        verticalAlignment: TextEdit.AlignTop
                        wrapMode: TextEdit.Wrap
                        onTextChanged: if (length > root.captionLimit) remove(root.captionLimit, length)
                        Accessible.name: qsTr("Caption")
                    }
                    TextField {
                        id: description
                        Layout.fillWidth: true
                        placeholderText: qsTr("Describe this for people who can't see it")
                        Accessible.name: placeholderText
                    }
                    Button {
                        text: qsTr("Choose another…")
                        flat: true
                        onClicked: chooser.open()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: root.kind === "text" || (root.hasFile && !root.isVideo)
                    enabled: !root.busy
                    Text { text: qsTr("Shown for"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                    SpinBox { id: shownFor; from: 3; to: 30; value: 5; Accessible.name: qsTr("Shown for") }
                    Text { Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("seconds"); color: Theme.secondaryLabel; font.pointSize: Theme.footnote }
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.kind === "media" && root.isVideo && video.duration > 30
                    text: qsTr("A 24-hour short stops at 30 seconds; the server keeps the start.")
                    color: Theme.secondaryLabel
                    font.pointSize: Theme.caption
                    wrapMode: Text.Wrap
                }
                }
            }

            Text {
                Layout.fillWidth: true
                visible: root.problem.length > 0
                text: root.problem
                textFormat: Text.PlainText
                color: Theme.destructive
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("This short is gone after 24 hours.")
                color: Theme.tertiaryLabel
                font.pointSize: Theme.caption
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                BusyIndicator { visible: root.busy; running: visible; implicitWidth: 20; implicitHeight: 20
                                Accessible.name: qsTr("Posting…") }
                Button { text: qsTr("Cancel"); flat: true; enabled: !root.busy; onClicked: root.close() }
                Button { text: qsTr("Share"); highlighted: true; enabled: root.canShare; onClicked: root.share() }
            }
        }
    }

    FileDialog {
        id: chooser
        title: qsTr("A picture or a video for your short")
        nameFilters: [qsTr("Images and video (*.png *.jpg *.jpeg *.gif *.webp *.heic *.mp4 *.mov *.webm)")]
        onAccepted: root.take(selectedFile)
    }
}
