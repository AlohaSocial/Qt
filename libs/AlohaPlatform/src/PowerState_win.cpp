// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/PowerState.h"

#include <windows.h>

namespace aloha::platform {

bool PowerState::saving()
{
    SYSTEM_POWER_STATUS status{};
    // SystemStatusFlag is 1 while battery saver is on (Windows 10 and later).
    return GetSystemPowerStatus(&status) != 0 && status.SystemStatusFlag == 1;
}

}  // namespace aloha::platform
