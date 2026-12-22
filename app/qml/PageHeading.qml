// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// The heading of one part of a page.
Text {
    textFormat: Text.PlainText
    Layout.fillWidth: true
    Layout.topMargin: Theme.s2
    color: Theme.label
    font.pointSize: Theme.headline
    font.weight: Font.DemiBold
    wrapMode: Text.Wrap
    Accessible.role: Accessible.Heading
    Accessible.name: text
}
