// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/NowPlayingService.h"

namespace aloha::platform {
namespace {
class NullNowPlaying final : public NowPlayingService {
public:
    void clear() override {}
    void update(const NowPlaying&) override {}
    [[nodiscard]] bool available() const override { return false; }
};
}  // namespace

#if defined(Q_OS_WIN)
std::unique_ptr<NowPlayingService> createWindowsNowPlaying();   // _win.cpp
#endif

#if !defined(Q_OS_MACOS) && !defined(Q_OS_LINUX) && !defined(Q_OS_FREEBSD)
std::unique_ptr<NowPlayingService> NowPlayingService::create()
{
#if defined(Q_OS_WIN)
    if (auto windows = createWindowsNowPlaying()) {
        return windows;
    }
#endif
    return std::make_unique<NullNowPlaying>();
}
#endif

std::unique_ptr<NowPlayingService> makeNullNowPlaying()
{
    return std::make_unique<NullNowPlaying>();
}

}  // namespace aloha::platform
