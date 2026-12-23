// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §5 — text and addresses another person wrote, made safe to show beside
// our own. Applied where they are decoded, so no view has to remember to.

#include <QString>
#include <QUrl>

namespace aloha::models {

/// Which of the invisible characters that reorder text to take out.
enum class BidiScope {
    /// U+202D and U+202E: in prose, where the rest is somebody's
    /// right-to-left writing.
    Overrides,
    /// Those, the embeddings (U+202A–202C) and the isolates (U+2066–2069):
    /// in a name, which is shown in the middle of our own sentences.
    Controls,
    /// Those and the marks U+200E, U+200F and U+061C: in a handle or a
    /// link's text, where an override turns "moc.live" into what reads as
    /// "evil.com" and nothing invisible belongs.
    All,
};

[[nodiscard]] QString withoutBidiControls(QString text, BidiScope scope);

/// A person's name on one line, without characters that reorder what
/// follows it.
[[nodiscard]] QString safeName(const QString& name);

/// An http or https address with a host. Pictures and media are only ever
/// loaded from one: a file: address in a post would make Windows sign in to
/// whatever server it names.
[[nodiscard]] bool isWebUrl(const QUrl& url);

}  // namespace aloha::models
