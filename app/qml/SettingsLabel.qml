// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Text {
    color: Theme.label
    font.pointSize: Theme.caption
    font.bold: true
    Accessible.role: Accessible.Heading
    Accessible.name: text
}
