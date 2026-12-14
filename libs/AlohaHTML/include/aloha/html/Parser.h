// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/html/RichText.h"

#include "aloha/models/Status.h"

namespace aloha::html {

/// Everything a status carries that the parser needs in order to resolve
/// mentions, hashtags and custom emoji.
struct ParseContext {
    QList<models::Mention>     mentions;
    QList<models::Tag>         tags;
    QList<models::CustomEmoji> emojis;
    /// Off for a Reduce Motion reader: animated custom emoji use their
    /// static_url instead. 14 §4 item 5.
    bool animateEmoji = true;
};

/// 01 §3 — a hand-written, allocation-light parser for the restricted HTML
/// subset Mastodon status content uses.
///
/// Qt's Text.RichText and QTextDocument are both far too slow for a scrolling
/// list, for the same reason NSAttributedString(html:) was forbidden on Apple.
class Parser {
public:
    using Context = ParseContext;

    [[nodiscard]] static RichText parse(const QString& html, const Context& = {});

    /// Convenience: everything a status carries, in one call.
    [[nodiscard]] static RichText parseStatus(const models::Status&,
                                              bool animateEmoji = true);

    /// The plain-text projection alone, without building styled output.
    /// Used at write time for the store's plain_text column.
    [[nodiscard]] static QString plainText(const QString& html);

    /// Decodes HTML entities. Exposed for the composer, which needs it for
    /// spoiler_text, and tested directly.
    [[nodiscard]] static QString decodeEntities(QStringView);

    /// Normalises a hashtag the way the server does: lowercase, no '#',
    /// at most 127 characters. #NextCloud and nextcloud are one tag — 05 §9.
    [[nodiscard]] static QString normaliseTag(QStringView);
};

}  // namespace aloha::html
