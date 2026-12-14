// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 02 §4 — the Link header is the only cursor the app reads.
//
//   Link: <…/timelines/home?limit=20&max_id=41>; rel="next",
//         <…/timelines/home?limit=20&min_id=60>; rel="prev"
//
// Every filter the caller sent survives into both links, which is how
// only_video paging works for free. Follow the URL; do not rebuild it.

#include <QList>
#include <QUrl>

#include <optional>

namespace aloha::network {

struct LinkHeader {
    std::optional<QUrl> next;
    std::optional<QUrl> prev;

    [[nodiscard]] static LinkHeader parse(QByteArrayView value);
    [[nodiscard]] bool isEmpty() const { return !next && !prev; }
};

template <typename T>
struct Paginated {
    QList<T> items;
    std::optional<QUrl> next;
    std::optional<QUrl> prev;
    /// Elements the lossy decoder dropped. Logged, never fatal — 04 §2 rule 1.
    int decodeFailures = 0;

    /// 02 §4 — a page shorter than `limit` is the last one. Note this is
    /// advisory only for /api/v1/notifications, which can return a short page
    /// while more remain: trust the header, not the count.
    [[nodiscard]] bool looksLikeLastPage(int limit) const
    {
        return items.size() < limit;
    }
};

}  // namespace aloha::network
