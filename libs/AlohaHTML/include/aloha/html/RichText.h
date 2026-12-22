// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QUrl>

namespace aloha::html {

enum class LinkKind { Url, Mention, Hashtag };

/// A resolved link target. Produced at parse time so onLinkActivated never
/// parses a URL at click time — 01 §3.
struct LinkTarget {
    LinkKind kind = LinkKind::Url;
    QUrl     url;         // for Url, and the fallback for the other two
    QString  accountId;   // Mention, when the status's mentions resolved it
    QString  acct;        // Mention
    QString  tag;         // Hashtag, normalised: lowercase, no '#'
};

/// The parser's output. 01 §3 — deliberately not a QTextDocument.
struct RichText {
    /// The narrow subset Qt Quick's Text element parses with its own fast
    /// parser. Never handed to Text.RichText, which is QTextDocument-backed
    /// and far too slow for a scrolling list.
    QString styled;

    /// Used for search, the store's plain_text column, and accessibility.
    QString plain;

    /// Indexed by the integer in an "aloha:N" href.
    QList<LinkTarget> links;

    /// Shortcode → URL, for the emoji image provider.
    QHash<QString, QUrl> emojis;

    [[nodiscard]] bool isEmpty() const { return plain.isEmpty(); }
    [[nodiscard]] const LinkTarget* resolve(const QString& href) const;

    /// `styled` with each link's own address in place of its "aloha:N": for a
    /// text shown outside a post's row (a profile, an announcement, a server
    /// page), where nobody is left to resolve the number.
    [[nodiscard]] QString styledWithAddresses() const;

    /// The href written into the styled output for link index i.
    [[nodiscard]] static QString hrefForIndex(int i);
    [[nodiscard]] static int indexForHref(const QString& href);
};

}  // namespace aloha::html
