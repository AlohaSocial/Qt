// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §5 — what a link in content from another server may do. A post's
// author writes its href; handed to the system as is, an smb: link makes the
// file manager connect to a share, file: opens something on this computer,
// and the app's own alohasocial: links act inside the app. One rule, the
// Apple app's (LinkSafety), decides:
//   - http and https pages open;
//   - mail, phone and any other app's scheme open only after the reader has
//     seen the full address and agreed;
//   - the app's own scheme, file:, javascript:, data: and the like never
//     open from content.

#include <QUrl>

namespace aloha::html {

enum class LinkPermission { Open, Ask, Never };

[[nodiscard]] LinkPermission linkPermission(const QUrl& url);

}  // namespace aloha::html
