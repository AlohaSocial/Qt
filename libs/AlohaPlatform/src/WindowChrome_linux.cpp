// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §2, 09 §3 — the Linux chromes. On GNOME (and the GTK desktops) the
// window has no system title bar: the app's header bars are the title bar,
// as in every libadwaita app, so the window is frameless and the QML offers
// moving, resizing and the window buttons. On Plasma the system draws the
// frame (Breeze's decoration) and the app keeps its menu bar under it.
#include "aloha/platform/SystemLook.h"
#include "aloha/platform/WindowChrome.h"

#include <QWindow>

namespace aloha::platform {
namespace {

class LinuxChrome final : public WindowChrome {
public:
    LinuxChrome() : look_(chooseLook({})) {}

    void apply(QWindow* window, const QColor&) override
    {
        if (window != nullptr && look_.headerBar) {
            window->setFlag(Qt::FramelessWindowHint, true);
        }
    }

    [[nodiscard]] ChromeMetrics metrics() const override
    {
        return lookMetrics(look_.look, look_.headerBar);
    }

private:
    LookChoice look_;
};

}  // namespace

WindowChrome& WindowChrome::instance()
{
    static LinuxChrome chrome;
    return chrome;
}

}  // namespace aloha::platform
