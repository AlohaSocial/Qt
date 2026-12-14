// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 01 §7 — the platform layer. #ifdef Q_OS_*, Objective-C++ and C++/WinRT live
// here and nowhere else, and every service has a null implementation so the
// app runs where one is missing.
//
// 05 §2 — the chrome follows local convention; the content layer does not.
// A chrome may not change a layout: it may not move a column, restructure a
// row, or hide a control.

#include <QColor>
#include <QObject>

class QWindow;

namespace aloha::platform {

/// What the chrome needs the content layer to know. The QML reads these
/// rather than asking which operating system it is on.
struct ChromeMetrics {
    /// Space to leave clear at the top of the sidebar so the window's own
    /// close/minimise/zoom controls do not sit on top of anything.
    int titleBarInset = 0;
    /// True when the window's content extends under the title bar, so the
    /// sidebar runs the full height of the window.
    bool contentUnderTitleBar = false;
    /// True when the platform draws a translucent material behind the
    /// chrome and the app should not paint its own opaque background there.
    bool vibrantSidebar = false;
    int  cornerRadius = 6;
    int  toolbarHeight = 44;
    /// GNOME: there is no system title bar; the app's header bars stand in
    /// for it (05 §2). The window is frameless and the content must offer
    /// moving, resizing and the window buttons itself.
    bool headerBar = false;
    /// "⌘" or "Ctrl".
    QString primaryModifier = QStringLiteral("Ctrl");
};

/// The metrics a look's chrome has wherever it is drawn: 48 px command
/// bars and 4 px corners for Fluent, 47 px header bars for Adwaita, 42 px
/// toolbars for Breeze, the Mac's own otherwise. Shared by the Windows and
/// Linux chromes and by previews of one look on another platform.
[[nodiscard]] ChromeMetrics lookMetrics(const QString& look, bool headerBar);

class WindowChrome {
public:
    virtual ~WindowChrome() = default;

    /// Applied once, after the window is created and before it is shown.
    /// `ground` is the colour the content paints, which the chrome may need
    /// in order to blend the title bar into it. Passed in rather than read
    /// off the window, so this layer stays independent of Qt Quick.
    virtual void apply(QWindow*, const QColor& ground) = 0;
    /// The colour scheme changed while the window is open: Windows' title
    /// bar is told to follow. A no-op where the system frame follows the
    /// app's appearance by itself.
    virtual void setDark(QWindow*, bool) {}
    [[nodiscard]] virtual ChromeMetrics metrics() const = 0;

    /// Returns the platform's implementation, or a null one that changes
    /// nothing.
    [[nodiscard]] static WindowChrome& instance();
};

}  // namespace aloha::platform
