// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §2, 09 §2 — the Windows 11 chrome: the system's caption buttons and
// title bar, dark when the app is dark, with the Mica backdrop the system
// draws behind it. Content never sits on Mica (05 §3).
#include "aloha/platform/WindowChrome.h"

#include <QOperatingSystemVersion>
#include <QWindow>

#include <windows.h>
#include <dwmapi.h>

namespace aloha::platform {
namespace {

// From dwmapi.h in the Windows 11 SDK; spelled out so an older SDK builds.
constexpr DWORD kUseImmersiveDarkMode = 20;    // DWMWA_USE_IMMERSIVE_DARK_MODE
constexpr DWORD kSystemBackdropType = 38;      // DWMWA_SYSTEMBACKDROP_TYPE
constexpr int kBackdropMainWindow = 2;         // DWMSBT_MAINWINDOW (Mica)

bool isWindows11_22H2()
{
    // DWMWA_SYSTEMBACKDROP_TYPE arrived in build 22621 (22H2), which is
    // also the minimum 09 §2 supports.
    return QOperatingSystemVersion::current()
        >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 22621);
}

class WindowsChrome final : public WindowChrome {
public:
    void apply(QWindow* window, const QColor& ground) override
    {
        if (window == nullptr) {
            return;
        }
        const auto hwnd = reinterpret_cast<HWND>(window->winId());
        setDarkFrame(hwnd, ground.lightness() < 128);
        if (isWindows11_22H2() && qEnvironmentVariableIntValue("ALOHA_NO_MICA") == 0) {
            // Mica in the title bar the system draws. The client area stays
            // opaque: a transparent Qt Quick surface under DWM is not
            // something this app relies on (05 §3 keeps content off Mica
            // anyway, and the sidebar wears Mica's own fallback colour).
            const int backdrop = kBackdropMainWindow;
            DwmSetWindowAttribute(hwnd, kSystemBackdropType, &backdrop, sizeof backdrop);
        }
    }

    void setDark(QWindow* window, bool dark) override
    {
        if (window != nullptr) {
            setDarkFrame(reinterpret_cast<HWND>(window->winId()), dark);
        }
    }

    [[nodiscard]] ChromeMetrics metrics() const override
    {
        return lookMetrics(QStringLiteral("fluent"), false);
    }

private:
    static void setDarkFrame(HWND hwnd, bool dark)
    {
        const BOOL value = dark ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &value, sizeof value);
    }
};

}  // namespace

WindowChrome& WindowChrome::instance()
{
    static WindowsChrome chrome;
    return chrome;
}

}  // namespace aloha::platform
