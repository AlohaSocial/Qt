// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/PowerState.h"

#import <Foundation/Foundation.h>

namespace aloha::platform {

bool PowerState::saving()
{
    return NSProcessInfo.processInfo.lowPowerModeEnabled;
}

}  // namespace aloha::platform
