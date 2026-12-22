// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/platform/NotificationService.h"

#include <QString>

namespace aloha::platform {

/// The document Windows draws a toast from (the "ToastGeneric" template). It
/// has no Windows in it, so it is tested on every machine.
[[nodiscard]] QString toastXml(const DesktopNotification& notification);

/// The toast's tag, by which it is replaced and taken back. Windows allows 64
/// characters, a key may be longer.
[[nodiscard]] QString toastTag(const QString& key);

}  // namespace aloha::platform
