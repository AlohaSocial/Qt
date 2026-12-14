// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One scrolling page of settings. Its own file so every page has the same
// margins and the same scroll behaviour without five copies of a ScrollView.
ScrollView {
    id: root
    default property alias content: inner.data

    clip: true
    contentWidth: availableWidth

    ColumnLayout {
        id: inner
        width: root.availableWidth - Theme.s5 * 2
        x: Theme.s5
        y: Theme.s4
        spacing: Theme.s3
    }
}
