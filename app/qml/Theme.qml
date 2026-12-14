// SPDX-License-Identifier: MIT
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
    readonly property color sidebarFill: chrome.vibrantSidebar ? "transparent"
                                                               : tokens.sidebarFill
    // On a vibrant window the scene composites against CoreAnimation, which
    // expects PREMULTIPLIED contents. Qt hands it straight alpha, so a bright
    // translucent fill is read as `src + dst*(1-a)` and saturates to white —
    // which is why the sidebar's 11%-white selection appeared as an opaque
    // box while darker fills looked about right. Premultiplying here produces
    // the intended result under that interpretation, and is identity when
    // vibrancy is off.
    function translucent(c, a) {
        return chrome.vibrantSidebar ? Qt.rgba(c.r * a, c.g * a, c.b * a, a)
                                     : Qt.rgba(c.r, c.g, c.b, a)
    }

    readonly property color sidebarSelected:
        dark ? translucent(Qt.rgba(1, 1, 1, 1), 0.11)
             : translucent(Qt.rgba(0, 0, 0, 1), 0.07)
    readonly property color sidebarHover:
        dark ? translucent(Qt.rgba(1, 1, 1, 1), 0.055)
             : translucent(Qt.rgba(0, 0, 0, 1), 0.035)
    /// A scrim over the material, so the sidebar stays dark enough for its
    /// text whatever the desktop behind the window happens to be.
    readonly property color sidebarScrim:
        chrome.vibrantSidebar
            ? translucent(dark ? Qt.rgba(0.09, 0.08, 0.07, 1)
                               : Qt.rgba(1, 1, 1, 1), dark ? 0.45 : 0.55)
            : "transparent"
    readonly property color label:          tokens.label
    readonly property color secondaryLabel: tokens.secondaryLabel
    readonly property color tertiaryLabel:  tokens.tertiaryLabel
    readonly property color accent:         tokens.accent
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
    readonly property real basePt: Math.max(Qt.application.font.pointSize, 13) * textScale

    // macOS metrics: 13 pt body, 11 pt secondary, which is what AppKit uses
    // for a source list and a message body.
    readonly property real caption:     basePt * tokens.captionRatio
    readonly property real footnote:    basePt * tokens.footnoteRatio
    readonly property real body:        basePt * tokens.bodyRatio
    readonly property real headline:    basePt * tokens.bodyRatio
    readonly property real title3:      basePt * tokens.title3Ratio
    readonly property real title1:      basePt * tokens.title1Ratio

    readonly property int s1: 4
    readonly property int s2: 8
    readonly property int s3: 12
    readonly property int s4: 16
    readonly property int s5: 24
    readonly property int s6: 32

    readonly property int radius: chrome.cornerRadius

    // 05 §3 — gated on the OS setting *and* the app's own, because Qt does
    // not surface the OS one on every platform and a person who asked for
    // less motion should get it regardless.
    readonly property bool reduceMotion: settings.reduceMotion
    readonly property int fast: reduceMotion ? 0 : 120
    readonly property int med:  reduceMotion ? 0 : 200
}
