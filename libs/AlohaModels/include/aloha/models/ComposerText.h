// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 §2 — character counting and the three games. Pure functions in the model
// layer so they are testable without a composer, and so the rule lives once.

#include "aloha/models/Instance.h"

#include <QString>

namespace aloha::models {

class ComposerText {
public:
    /// 07 §2 — a URL counts as a fixed cost whatever its length, and the
    /// spoiler text counts against the same budget, as Mastodon does.
    [[nodiscard]] static int characterCount(const QString& body,
                                            const QString& spoiler,
                                            const ServerLimits&);

    /// A post written here and a post written in the web app must say the
    /// same thing — 07 §2. `/dice`, `/flip` and `/pick` are replaced by their
    /// result *before* the post is sent, so what travels is plain text and a
    /// Mastodon reader sees exactly what a reader here sees. Nothing is
    /// rolled on the server and nothing can be re-rolled afterwards.
    [[nodiscard]] static QString playGames(const QString& body);
    /// Which games a post has to play. Never shows a number: the roll happens
    /// once, at the moment of posting.
    [[nodiscard]] static QStringList pendingGames(const QString& body);

    static constexpr int kMinDiceSides = 2;
    static constexpr int kMaxDiceSides = 1000;
    static constexpr int kMaxPickOptions = 20;
    /// 07 §2 — a short post can go out drawn big on colour.
    static constexpr int kMaxCardCharacters = 120;
};

}  // namespace aloha::models
