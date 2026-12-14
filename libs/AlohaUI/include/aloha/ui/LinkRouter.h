// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §5 / 09 §6 — where a link in a post, a bio or a pasted address goes.
// A plain web link goes to the browser. A link that looks like a post or a
// profile on some fediverse server is looked up through the reader's own
// server first (GET /api/v2/search?resolve=true) and opened in the app when
// the server knows it, because a thread in the browser is a thread you
// cannot reply to. Anything the lookup does not settle goes to the browser:
// the browser is never worse than a dead click.
//
// These are pure functions so the routing decision is testable without a
// network, a window or a browser.

#include "aloha/models/Account.h"
#include "aloha/models/Status.h"

#include <QList>
#include <QUrl>

namespace aloha::ui {

struct LinkShape {
    enum class Kind {
        Web,       ///< not worth a lookup: straight to the browser
        Profile,   ///< /@name, /users/name
        Post,      ///< /@name/123, /users/name/statuses/123, /notice/…, …
        Hashtag,   ///< /tags/name
    };
    Kind kind = Kind::Web;
    /// For a hashtag, the tag without '#'.
    QString tag;
};

/// What a URL looks like. Only https is looked up; well-known sites that are
/// never fediverse servers, and paths ending in a file extension, are web.
/// Nextcloud Social's /index.php/apps/social/ and /apps/social/ prefixes are
/// stripped first, so its addresses classify like Mastodon's.
[[nodiscard]] LinkShape classifyLink(const QUrl& url);

/// host + path, lower-cased host, no trailing slash, query or fragment —
/// the form two spellings of one address agree on.
[[nodiscard]] QString normalisedLink(const QUrl& url);

struct LinkRoute {
    enum class Kind { Browser, Thread, Profile };
    Kind kind = Kind::Browser;
    /// The status id (Thread) or account id (Profile) on the reader's server.
    QString id;
};

/// Reads a resolve=true search answer for `link`. An exact url/uri match
/// wins; a single unambiguous result of the kind the link's shape promises
/// is accepted; anything else is the browser. A full-text hit that merely
/// mentions the address is not the post at the address.
[[nodiscard]] LinkRoute routeFromSearch(const QUrl& link, const LinkShape& shape,
                                        const QList<models::Status>& statuses,
                                        const QList<models::Account>& accounts);

}  // namespace aloha::ui
