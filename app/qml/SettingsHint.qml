// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// The explanatory line under a control. Secondary in colour but never
// smaller than caption, because an explanation nobody can read is decoration.
Text {
    Layout.fillWidth: true
    textFormat: Text.PlainText
    color: Theme.tertiaryLabel
    font.pointSize: Theme.caption
    wrapMode: Text.Wrap
}
