// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 11 §2 — pictures this app makes on the way to a post: pasted ones, filtered
// copies, text cards. They may show anything, so they are never left where
// another user of the computer can read them, and go once the post is sent
// or its draft is deleted.

#include <QSet>
#include <QString>
#include <QUrl>

namespace aloha::ui::privatemedia {

/// Where they are kept: a folder only its owner can open.
[[nodiscard]] QString folder();
/// A new, empty file there that only its owner can read. `suffix` is "png".
/// Empty when it cannot be made.
[[nodiscard]] QString newFile(const QString& suffix);
[[nodiscard]] bool isOurs(const QUrl& file);
/// Keeps a file through every sweep until it is released, which removes it.
void hold(const QUrl& file);
void release(const QUrl& file);
/// Removes every file there except `keep` (absolute paths) and what is held.
void sweep(const QSet<QString>& keep);

}  // namespace aloha::ui::privatemedia
