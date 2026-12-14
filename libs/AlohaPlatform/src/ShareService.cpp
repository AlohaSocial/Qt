// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/ShareService.h"

namespace aloha::platform {

// The null implementation: no share sheet on this platform.
#if !defined(Q_OS_MACOS)
bool ShareService::available()
{
    return false;
}

bool ShareService::share(QWindow*, const QUrl&, const QRect&)
{
    return false;
}
#endif

}  // namespace aloha::platform
