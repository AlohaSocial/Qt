// SPDX-License-Identifier: MIT
#pragma once

// 05 §2 — Aloha.Design exposes a Chrome singleton whose values the chrome
// loader sets once at startup. The content layer reads them and never asks
// which operating system it is on.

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

    /// Applied after the window exists and before it is shown.
    Q_INVOKABLE void applyTo(QQuickWindow*);

    /// The shortcut list, for the ? overlay and Settings → About. Generated
    /// from the same table the menu bar is built from, so a shortcut cannot
    /// be documented without existing — 05 §4.
    Q_INVOKABLE QVariantList shortcuts() const;

private:
    platform::ChromeMetrics metrics_;
    bool nativeMenuBar_ = false;
};

}  // namespace aloha::ui
