// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/WindowChrome.h"

namespace aloha::platform {
namespace {

/// 01 §7 — every interface has a null implementation, so the app runs on a
/// platform where a service is unavailable and the corresponding setting is
/// shown disabled with the reason, never as a broken control.
class NullChrome final : public WindowChrome {
public:
    void apply(QWindow*, const QColor&) override {}
    [[nodiscard]] ChromeMetrics metrics() const override { return {}; }
};

}  // namespace

ChromeMetrics lookMetrics(const QString& look, bool headerBar)
{
    ChromeMetrics m;
    if (look == QLatin1String("fluent")) {
        m.cornerRadius = 4;
        m.toolbarHeight = 48;
    } else if (look == QLatin1String("adwaita")) {
        m.cornerRadius = 6;
        m.toolbarHeight = 47;
        m.headerBar = headerBar;
        m.contentUnderTitleBar = headerBar;
    } else if (look == QLatin1String("breeze")) {
        m.cornerRadius = 5;
        m.toolbarHeight = 42;
    }
    return m;
}

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN) && !defined(Q_OS_LINUX) && !defined(Q_OS_FREEBSD)
WindowChrome& WindowChrome::instance()
{
    static NullChrome chrome;
    return chrome;
}
#endif

}  // namespace aloha::platform
