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
//
// And what a link shows has to agree with where it goes: a sender writes both
// the text and the class="mention" of a link, so neither is believed alone.

#include <QString>
#include <QUrl>

#include <optional>

namespace aloha::html {

enum class LinkPermission { Open, Ask, Never };

[[nodiscard]] LinkPermission linkPermission(const QUrl& url);

/// The host a link's visible text names, if it reads as an address or a
/// handle: "https://www.example.com/page", "example.com/page",
/// "@bob@example.com". Nothing for ordinary words.
[[nodiscard]] std::optional<QString> claimedHost(QStringView text);

/// Whether `claimed`, the host a link's text shows, honestly describes
/// `actual`, where it goes. A subdomain of the shown host is the same
/// owner's; "www." is noise either way.
[[nodiscard]] bool hostMatches(const QString& actual, const QString& claimed);

/// The handle a profile's address spells: /@bob and /users/bob on
/// a.example are bob@a.example. Empty where it spells none.
[[nodiscard]] QString handleFromProfileUrl(const QUrl& url);

/// Whether a mention's text names the account it links to: the same
/// username and, where the text spells a server, that account's own server
/// or the one its address is on. Mastodon writes "@bob", Misskey
/// "@bob@host"; both pass.
[[nodiscard]] bool textNamesAccount(QStringView text, const QString& acct, const QUrl& url);

}  // namespace aloha::html
