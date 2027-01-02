// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// 05 §3 — semantic roles only in view code; never a literal colour in a view.
// The values themselves live in AlohaDesign, not here: a literal in a QML
// singleton is a value no test can read, and 12 §3's contrast requirements
// have to be checked by the build rather than by eye. What stays here is
// what depends on window state the library cannot see — the vibrancy
// premultiplication and the chrome-derived metrics.
QtObject {
    id: root

    // 05 §3 — Settings → Appearance → Colour scheme resolves the scheme
    // (following the system live when asked to) and writes it to the
    // tokens; this reads it back, so there is one definition of it.
    readonly property bool dark: tokens.dark

    readonly property color background:     tokens.background
    readonly property color surface:        tokens.surface
    readonly property color surfaceRaised:  tokens.surfaceRaised
    readonly property color separator:      tokens.separator

    // 05 §3 — where the platform has a material, it is used as the platform
    // intends: behind chrome only, never behind content. On a vibrant
    // sidebar the app paints nothing and lets the material show through.
    readonly property color sidebarFill: Theme.bridge.vibrantSidebar ? "transparent"
                                                               : tokens.sidebarFill
    // On a vibrant window the scene composites against CoreAnimation, which
    // expects PREMULTIPLIED contents. Qt hands it straight alpha, so a bright
    // translucent fill is read as `src + dst*(1-a)` and saturates to white —
    // which is why the sidebar's 11%-white selection appeared as an opaque
    // box while darker fills looked about right. Premultiplying here produces
    // the intended result under that interpretation, and is identity when
    // vibrancy is off.
    function translucent(c, a) {
        return Theme.bridge.vibrantSidebar ? Qt.rgba(c.r * a, c.g * a, c.b * a, a)
                                     : Qt.rgba(c.r, c.g, c.b, a)
    }

    // 05 §2 — the platform's look. Chrome components (the sidebar's
    // selection, the header bars, the source switcher) read these; the
    // content layer does not.
    /// The chrome bridge, held once (a context property).
    readonly property var bridge: chrome
    readonly property string look: Theme.bridge.look
    /// GNOME: the header bars are the window's title bar.
    readonly property bool headerBar: Theme.bridge.headerBar
    /// GNOME: a main menu button carries the menu bar.
    readonly property bool primaryMenu: Theme.bridge.primaryMenu
    readonly property bool fluent: look === "fluent"
    readonly property bool adwaita: look === "adwaita"
    readonly property bool breeze: look === "breeze"

    /// One height for every column's header, so neighbouring headers line
    /// up — and on GNOME they are the window's title bar.
    readonly property int headerHeight: Theme.bridge.toolbarHeight
    /// Space occupied by the interactive edge of a client-drawn window frame.
    readonly property int windowResizeGrip: 6

    // The sidebar row, as each platform draws a navigation list: AppKit's
    // source list, WinUI's NavigationView, GTK's .navigation-sidebar,
    // Breeze's item view.
    readonly property int sidebarRowHeight: fluent ? 36 : adwaita ? 36 : breeze ? 32 : 28
    readonly property int sidebarRowRadius: fluent ? 4 : breeze ? 3 : 6
    /// WinUI marks the selected item with a short accent pill at its start.
    readonly property bool sidebarAccentBar: fluent
    /// AppKit marks the selection with weight as well as fill; the others
    /// with fill alone.
    readonly property bool sidebarSelectionBold: !fluent && !adwaita && !breeze
    /// The selected item's icon: the accent on macOS, the text colour
    /// elsewhere.
    readonly property bool sidebarAccentIcon: !fluent && !adwaita && !breeze

    readonly property color sidebarSelected:
        breeze  ? Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.32 : 0.22)
      : fluent  ? (dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0, 0, 0, 0.055))
      : adwaita ? (dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 6 / 255, 0.10))
      : dark ? translucent(Qt.rgba(1, 1, 1, 1), 0.11)
             : translucent(Qt.rgba(0, 0, 0, 1), 0.07)
    readonly property color sidebarHover:
        breeze  ? Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.16 : 0.10)
      : fluent  ? (dark ? Qt.rgba(1, 1, 1, 0.045) : Qt.rgba(0, 0, 0, 0.035))
      : adwaita ? (dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0, 0, 6 / 255, 0.07))
      : dark ? translucent(Qt.rgba(1, 1, 1, 1), 0.055)
             : translucent(Qt.rgba(0, 0, 0, 1), 0.035)
    /// Breeze frames a selected or hovered item in the highlight colour.
    readonly property color sidebarSelectionBorder:
        breeze ? Qt.rgba(accent.r, accent.g, accent.b, 0.75) : "transparent"
    readonly property color sidebarHoverBorder:
        breeze ? Qt.rgba(accent.r, accent.g, accent.b, 0.45) : "transparent"

    /// A neutral fill for controls the app draws itself, as each platform
    /// fills a button: libadwaita's alpha(currentColor, .1), WinUI's
    /// ControlFillColorDefault, Breeze's button colour.
    readonly property color controlFill:
        adwaita ? (dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 6 / 255, 0.08))
      : fluent  ? (dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(1, 1, 1, 0.7))
      : surfaceRaised
    readonly property color controlFillHover:
        adwaita ? (dark ? Qt.rgba(1, 1, 1, 0.15) : Qt.rgba(0, 0, 6 / 255, 0.12))
      : fluent  ? (dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0.98, 0.98, 0.98, 0.5))
      : Qt.darker(surfaceRaised, dark ? 0.85 : 1.05)
    readonly property int controlRadius: fluent ? 4 : breeze ? 5 : 6
    /// A scrim over the material, so the sidebar stays dark enough for its
    /// text whatever the desktop behind the window happens to be.
    readonly property color sidebarScrim:
        Theme.bridge.vibrantSidebar
            ? translucent(dark ? Qt.rgba(0.09, 0.08, 0.07, 1)
                               : Qt.rgba(1, 1, 1, 1), dark ? 0.45 : 0.55)
            : "transparent"
    readonly property color label:          tokens.label
    readonly property color secondaryLabel: tokens.secondaryLabel
    readonly property color tertiaryLabel:  tokens.tertiaryLabel
    readonly property color accent:         tokens.accent
    /// Text on the accent: white, or black on a light one.
    readonly property color accentText:     tokens.accentText
    readonly property color accentMuted:    tokens.accentMuted
    readonly property color destructive:    tokens.destructive

    readonly property color boost:     tokens.boost
    readonly property color favourite: tokens.favourite
    readonly property color bookmark:  tokens.bookmark
    readonly property color mention:   accent
    readonly property color hashtag:   accent

    // 05 §3 — a named scale, as multipliers of a base size, never fixed
    // points in a view. textScale is the app's own control.
    readonly property real textScale: tokens.textScale
    // macOS: 13 pt body, 11 pt secondary, which is what AppKit uses for a
    // source list and a message body — Qt reports 13 there already, and the
    // floor guards an odd report. Elsewhere the desktop's own interface
    // size is the body size (Noto Sans 10 pt on Plasma, Adwaita Sans 11 pt on
    // GNOME; WinUI's 14 px body, 10.5 pt, on Windows), as every native app on it uses.
    readonly property real basePt: (look === "mac" ? Math.max(Qt.application.font.pointSize, 13)
                                  : fluent ? Math.max(Qt.application.font.pointSize, 10.5)
                                  : Math.max(Qt.application.font.pointSize, 8))
                                   * textScale

    readonly property real caption:     basePt * tokens.captionRatio
    readonly property real footnote:    basePt * tokens.footnoteRatio
    readonly property real body:        basePt * tokens.bodyRatio
    readonly property real headline:    basePt * tokens.bodyRatio
    readonly property real title3:      basePt * tokens.title3Ratio
    readonly property real title1:      basePt * tokens.title1Ratio

    // G81 — the person's density, serif and numbers choices.
    readonly property string density: typeof settings !== "undefined" && settings ? settings.density : "comfortable"
    /// The vertical padding of a timeline row.
    readonly property int rowPad: density === "compact" ? 10 : density === "spacious" ? 22 : 16
    readonly property bool showCounts: typeof settings === "undefined" || !settings || settings.showCounts
    readonly property bool serifBody: typeof settings !== "undefined" && settings ? settings.serifBody : false
    /// A reading serif that is on this system: Charter and New York's
    /// stand-ins on macOS, Georgia on Windows, Noto or DejaVu on Linux.
    readonly property string serifFamily: {
        const have = Qt.fontFamilies()
        for (const f of ["Charter", "Iowan Old Style", "Georgia", "Noto Serif", "Source Serif 4",
                         "Source Serif Pro", "DejaVu Serif", "Liberation Serif", "Times New Roman"]) {
            if (have.indexOf(f) >= 0) return f
        }
        return "serif"
    }
    readonly property string bodyFamily: serifBody ? serifFamily : Qt.application.font.family

    readonly property int s1: 4
    readonly property int s2: 8
    readonly property int s3: 12
    readonly property int s4: 16
    readonly property int s5: 24
    readonly property int s6: 32

    readonly property int radius: Theme.bridge.cornerRadius

    /// Text from a server or another person, as a control shows it. A Text
    /// takes textFormat: Text.PlainText; a Button, a MenuItem, a dialog's
    /// title and a tooltip guess whether their text is markup, and load the
    /// pictures it names (or, in a button's label, crash on them). An invisible word joiner behind each "<" (and
    /// in "&lt;") keeps the guess at plain text in every style.
    function plain(text: var): string {
        return String(text ?? "").replace(/</g, "<\u2060").replace(/&(?=lt;)/gi, "&\u2060")
    }

    // 05 §3 — gated on the OS setting *and* the app's own, because Qt does
    // not surface the OS one on every platform and a person who asked for
    // less motion should get it regardless.
    readonly property bool reduceMotion: settings.reduceMotion
    readonly property int fast: reduceMotion ? 0 : 120
    readonly property int med:  reduceMotion ? 0 : 200
}
