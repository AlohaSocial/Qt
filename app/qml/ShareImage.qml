// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// G39 — Share as image: the post drawn as a card on a soft ground, saved as
// a PNG or copied to paste anywhere.
Popup {
    id: root
    property string statusId: ""
    property var card: ({})
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, (parent ? parent.width : 560) - Theme.s6)
    padding: Theme.s4

    function openFor(id) {
        root.statusId = id
        root.card = session.statusCard(id)
        if (root.card.author !== undefined) root.open()
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.s3

        Text { text: qsTr("Share as Image"); color: Theme.label; font.pointSize: Theme.title3; font.weight: Font.DemiBold }

        // The picture: the card on a tinted ground, at twice the pixels.
        Rectangle {
            id: picture
            Layout.fillWidth: true
            implicitHeight: postCard.implicitHeight + Theme.s6 * 2
            color: Qt.tint(Theme.background, Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18))
            radius: 10
            PostCard {
                id: postCard
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                          margins: Theme.s6 }
                card: root.card
                branded: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Close"); flat: true; onClicked: root.close() }
            Button {
                text: qsTr("Copy")
                onClicked: picture.grabToImage((result) => session.copyImage(result.image),
                                               Qt.size(picture.width * 2, picture.height * 2))
            }
            Button {
                text: qsTr("Save…")
                highlighted: true
                onClicked: saveDialog.open()
            }
        }
    }

    FileDialog {
        id: saveDialog
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG image (*.png)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        onAccepted: {
            const target = selectedFile
            picture.grabToImage((result) => {
                session.toast(result.saveToFile(target) ? qsTr("Saved") : qsTr("Couldn't write there."))
            }, Qt.size(picture.width * 2, picture.height * 2))
        }
    }
}
