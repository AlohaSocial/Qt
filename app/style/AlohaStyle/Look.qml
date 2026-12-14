// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// 05 §2 — AlohaStyle's flavours: libadwaita's look for GNOME and the GTK
// desktops, and Breeze's for Plasma where KDE's own style is missing. The
// colours come from the application palette, which the app keeps equal to
// its design tokens (StylePalette); this holds the shapes and the tints.
QtObject {
    readonly property string flavour: typeof chrome === "undefined" ? "adwaita"
                                      : chrome.look === "breeze" || chrome.look === "mac"
                                        ? chrome.look : "adwaita"
    /// AppKit's controls are framed and highlight menu items with the
    /// accent, as Breeze's are; the mac flavour is the breeze drawing at
    /// AppKit's sizes.
    readonly property bool mac: flavour === "mac"
    readonly property bool breeze: flavour === "breeze" || mac
    readonly property bool adwaita: !breeze
    readonly property bool dark: typeof tokens !== "undefined" ? tokens.dark : false

    readonly property int controlHeight: mac ? 26 : breeze ? 32 : 34
    readonly property int radius: mac ? 6 : breeze ? 5 : 6
    readonly property int popupRadius: mac ? 8 : breeze ? 5 : 12
    readonly property int itemRadius: mac ? 4 : breeze ? 3 : 6
    readonly property int indicatorSize: mac ? 15 : breeze ? 18 : 16
    readonly property int padding: mac ? 4 : breeze ? 6 : 8
    readonly property int horizontalPadding: mac ? 10 : breeze ? 10 : 12

    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    function mix(a, b, t) {
        return Qt.rgba(a.r * t + b.r * (1 - t), a.g * t + b.g * (1 - t),
                       a.b * t + b.b * (1 - t), 1)
    }

    /// libadwaita fills a button with its text colour at 10 %, 15 % on
    /// hover, 30 % pressed; Breeze with the button colour, framed.
    function buttonFill(control) {
        const fg = control.palette.buttonText
        if (breeze) {
            const base = control.palette.button
            return control.down ? mix(control.palette.highlight, base, 0.25)
                 : control.hovered ? mix(control.palette.highlight, base, 0.06) : base
        }
        return alpha(fg, control.down ? 0.28 : control.hovered ? 0.15 : 0.10)
    }
    /// Breeze's button frame: text mixed into the button colour, the
    /// highlight on hover and focus.
    function frameColour(control) {
        if (control.visualFocus || control.hovered || control.down) {
            return control.palette.highlight
        }
        return alpha(control.palette.buttonText, dark ? 0.22 : 0.25)
    }
    readonly property color focusRingAlpha: "transparent"
}
