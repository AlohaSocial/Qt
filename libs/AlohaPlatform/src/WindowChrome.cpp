// SPDX-License-Identifier: MIT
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

#if !defined(Q_OS_MACOS)
WindowChrome& WindowChrome::instance()
{
    static NullChrome chrome;
    return chrome;
}
#endif

}  // namespace aloha::platform
