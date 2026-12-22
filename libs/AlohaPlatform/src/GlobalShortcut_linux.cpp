// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalGlobalShortcut.h"

namespace aloha::platform {

std::unique_ptr<GlobalShortcut> GlobalShortcut::create()
{
    return std::make_unique<PortalGlobalShortcut>();
}

}  // namespace aloha::platform
