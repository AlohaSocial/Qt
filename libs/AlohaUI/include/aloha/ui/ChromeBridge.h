// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §2 — Aloha.Design exposes a Chrome singleton whose values the chrome
// loader sets once at startup. The content layer reads them and never asks
// which operating system it is on.

#include "aloha/platform/SystemLook.h"
#include "aloha/platform/WindowChrome.h"

#include <QObject>

class QQuickWindow;

namespace aloha::ui {

class ChromeBridge : public QObject {
    Q_OBJECT

    Q_PROPERTY(int titleBarInset READ titleBarInset CONSTANT)
    Q_PROPERTY(bool contentUnderTitleBar READ contentUnderTitleBar CONSTANT)
    Q_PROPERTY(bool vibrantSidebar READ vibrantSidebar CONSTANT)
    Q_PROPERTY(int cornerRadius READ cornerRadius CONSTANT)
    Q_PROPERTY(int toolbarHeight READ toolbarHeight CONSTANT)
    Q_PROPERTY(QString primaryModifier READ primaryModifier CONSTANT)
    Q_PROPERTY(bool nativeMenuBar READ nativeMenuBar CONSTANT)
    /// 05 §2 — "mac", "fluent", "adwaita" or "breeze". The content layer
    /// does not branch on it; chrome components (the sidebar's selection,
    /// the header bar, window buttons) do.
    Q_PROPERTY(QString look READ look CONSTANT)
    /// The Qt Quick Controls style in use ("FluentWinUI3", "org.kde.desktop",
    /// "AlohaStyle").
    Q_PROPERTY(QString quickStyle READ quickStyle CONSTANT)
    /// GNOME: the window has no system title bar; the app's header bars are
    /// the title bar, with the window buttons and the main menu in them.
    Q_PROPERTY(bool headerBar READ headerBar CONSTANT)
    /// GNOME: a main menu button stands in for the menu bar.
    Q_PROPERTY(bool primaryMenu READ primaryMenu CONSTANT)
    /// The live system values: accent colour, window buttons.
    Q_PROPERTY(aloha::platform::SystemAppearance* system READ system CONSTANT)

public:
    explicit ChromeBridge(QObject* parent = nullptr);

    [[nodiscard]] int titleBarInset() const { return metrics_.titleBarInset; }
    [[nodiscard]] bool contentUnderTitleBar() const
    {
        return metrics_.contentUnderTitleBar;
    }
    [[nodiscard]] bool vibrantSidebar() const { return metrics_.vibrantSidebar; }
    [[nodiscard]] int cornerRadius() const { return metrics_.cornerRadius; }
    [[nodiscard]] int toolbarHeight() const { return metrics_.toolbarHeight; }
    [[nodiscard]] QString primaryModifier() const { return metrics_.primaryModifier; }
    [[nodiscard]] bool nativeMenuBar() const { return nativeMenuBar_; }
    void setNativeMenuBar(bool value) { nativeMenuBar_ = value; }

    [[nodiscard]] QString look() const { return look_.look; }
    [[nodiscard]] QString quickStyle() const { return look_.quickStyle; }
    [[nodiscard]] bool headerBar() const { return look_.headerBar; }
    [[nodiscard]] bool primaryMenu() const { return look_.primaryMenu && !nativeMenuBar_; }
    [[nodiscard]] platform::SystemAppearance* system() const { return system_; }
    /// Set once in main.cpp, before the QML loads.
    void setLook(const platform::LookChoice& look, platform::SystemAppearance* system);

    /// The colour scheme changed: the system frame follows (Windows).
    Q_INVOKABLE void setDark(QQuickWindow*, bool dark);

    /// Applied after the window exists and before it is shown.
    Q_INVOKABLE void applyTo(QQuickWindow*);

    /// The shortcut list, for the ? overlay and Settings → About. Generated
    /// from the same table the menu bar is built from, so a shortcut cannot
    /// be documented without existing — 05 §4.
    Q_INVOKABLE QVariantList shortcuts() const;

private:
    platform::ChromeMetrics metrics_;
    bool nativeMenuBar_ = false;
    platform::LookChoice look_{QStringLiteral("mac"), QStringLiteral("AlohaStyle"), false, false};
    platform::SystemAppearance* system_ = nullptr;
};

}  // namespace aloha::ui
