// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §3 — whether the system is saving power, so that checking for new posts
// can slow down with it.

namespace aloha::platform {

class PowerState {
public:
    /// Low Power Mode on macOS, battery saver on Windows, the power-saver
    /// profile on Linux. Never blocks: on Linux the profile service is asked
    /// in the background and the last answer is returned.
    [[nodiscard]] static bool saving();
};

}  // namespace aloha::platform
