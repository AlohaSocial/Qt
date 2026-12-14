// SPDX-License-Identifier: MIT
#pragma once

// 05 §2 — the chrome follows local convention. This is where the app learns
// which convention: which desktop it is on, which Qt Quick Controls style
// draws that desktop's controls, and what the person has set there — the
// accent colour, the interface font, the window buttons.
//
// Deciding is pure (a function of the OS, XDG_CURRENT_DESKTOP and what is
// installed), so tests cover every desktop from any one of them. Reading the
// live values is per platform: QPalette/QStyleHints where Qt already knows,
// the XDG Settings portal on GNOME, where it does not.

#include <QColor>
#include <QFont>
#include <QObject>
#include <QStringList>

namespace aloha::platform {

/// "mac", "fluent" (Windows 11), "adwaita" (GNOME and the other GTK
/// desktops) or "breeze" (KDE Plasma, LXQt).
struct LookChoice {
    QString look;
    /// The Qt Quick Controls style that draws it: "FluentWinUI3",
    /// "org.kde.desktop", "AlohaStyle" (the app's own, for GNOME and as the
    /// fallback) or "Basic" (macOS, see main.cpp).
    QString quickStyle;
    /// GNOME draws its own title bar into the window (a header bar) and has
    /// a main menu where other desktops have a menu bar.
    bool headerBar = false;
    bool primaryMenu = false;
};

/// The look a desktop gets. `os` is "macos", "windows" or "linux";
/// `override` is ALOHA_LOOK or --look, and wins when it names a look.
[[nodiscard]] QString lookFor(const QString& os, const QString& xdgCurrentDesktop,
                              const QString& override = {});

/// The Qt Quick Controls style for a look, given the styles installed.
/// `override` (ALOHA_STYLE) wins when it is installed.
[[nodiscard]] QString quickStyleFor(const QString& look, const QStringList& installed,
                                    const QString& override = {});

/// Which of the styles quickStyleFor() cares about can be imported from
/// these QML import paths ("FluentWinUI3", "org.kde.desktop").
[[nodiscard]] QStringList installedQuickStyles(const QStringList& importPaths);

/// Everything above, for this process: environment, OS and import paths.
[[nodiscard]] LookChoice chooseLook(const QStringList& importPaths);

/// GNOME's `button-layout` ("appmenu:minimize,maximize,close") as the
/// buttons on each side. Unknown names are dropped; "appmenu" and "icon"
/// are not window buttons and are dropped too.
struct WindowButtons {
    QStringList left;
    QStringList right;
};
[[nodiscard]] WindowButtons parseButtonLayout(const QString& layout);

/// GNOME's font-name ("Adwaita Sans 11", "Cantarell Bold 10.5") as a font.
[[nodiscard]] QFont parseGnomeFont(const QString& fontName);

/// The live system values. One per process; QML reads it as `chrome.system`
/// through ChromeBridge.
class SystemAppearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QStringList windowButtonsLeft READ windowButtonsLeft NOTIFY changed)
    Q_PROPERTY(QStringList windowButtonsRight READ windowButtonsRight NOTIFY changed)

public:
    explicit SystemAppearance(const QString& look, QObject* parent = nullptr);

    /// The person's accent colour, or invalid where the desktop has none.
    [[nodiscard]] QColor accent() const { return accent_; }
    /// The desktop's interface font, where Qt does not already apply it
    /// (GNOME); invalid family otherwise.
    [[nodiscard]] QFont font() const { return font_; }
    [[nodiscard]] bool hasFont() const { return !font_.family().isEmpty(); }
    [[nodiscard]] QStringList windowButtonsLeft() const { return buttons_.left; }
    [[nodiscard]] QStringList windowButtonsRight() const { return buttons_.right; }

Q_SIGNALS:
    void changed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void readFromQt();
    void readFromPortal();
    void applyPortalValue(const QString& ns, const QString& key, const QVariant& value);

    QString look_;
    QColor accent_;
    QFont font_;
    WindowButtons buttons_;
};

}  // namespace aloha::platform
