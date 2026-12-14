// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G31 — the operating system's own share sheet, for "Share…" in a post's
// menu. 01 §7: the platform code lives here and nowhere else.
//
// macOS has one (NSSharingServicePicker). Windows has DataTransferManager,
// which needs C++/WinRT interop this layer does not have yet; Linux has none.
// Where available() is false the menu item is absent, not disabled.

#include <QRect>
#include <QString>
#include <QUrl>

class QWindow;

namespace aloha::platform {

class ShareService {
public:
    [[nodiscard]] static bool available();
    /// Shows the share sheet for `url` beside `anchor` (window coordinates,
    /// device-independent pixels). Returns false when no sheet was shown —
    /// no native window, or no sheet on this platform.
    static bool share(QWindow* window, const QUrl& url, const QRect& anchor);
};

}  // namespace aloha::platform
