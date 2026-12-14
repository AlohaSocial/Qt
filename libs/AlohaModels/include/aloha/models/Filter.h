// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Enums.h"
#include "aloha/models/Json.h"

namespace aloha::models {

struct FilterKeyword {
    QString id;
    QString keyword;
    bool    wholeWord = false;
};

/// 05 §10 — v2 only. A filter of three words is three ids in v1 and one in v2,
/// and an editor that mixed the two would delete the wrong row.
struct FilterV2 {
    QString id;
    QString title;
    QList<FilterContext> contexts;
    QStringList contextsRaw;
    FilterAction action = FilterAction::Warn;
    QString actionRaw;
    std::optional<QDateTime> expiresAt;
    QList<FilterKeyword> keywords;
    /// G79 — single posts added to the filter ("Filter this post…").
    QStringList statusIds;

    [[nodiscard]] bool isExpired(const QDateTime& now) const;
    [[nodiscard]] bool appliesIn(FilterContext) const;
    /// Whole-word matching honours word boundaries; otherwise a substring.
    [[nodiscard]] bool matches(const QString& plainText) const;

    static Decoded<FilterV2> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

}  // namespace aloha::models
