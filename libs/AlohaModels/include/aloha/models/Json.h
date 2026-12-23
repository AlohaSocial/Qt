// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §2 — the decoding rules. These are load-bearing: Nextcloud Social is a
// partial implementation and other servers are forks of forks, so a strict
// decoder fails on real data.

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QUrl>

#include <expected>
#include <optional>

namespace aloha::models {

struct DecodeError {
    QString pointer;  // JSON pointer of the offending field, e.g. "/account/id"
    QString reason;

    [[nodiscard]] QString toString() const { return pointer + QStringLiteral(": ") + reason; }
};

template <typename T>
using Decoded = std::expected<T, DecodeError>;

/// Rule 4: ids are QString, always, everywhere, even where a server sends a
/// number. Nextcloud Social uses numeric nids; Mastodon uses snowflake
/// strings. Never parse an id as an integer for ordering — and in C++ never as
/// int, where a snowflake overflows silently.
[[nodiscard]] QString readId(const QJsonValue& v);

/// Whether id `a` is newer than id `b` on the same server. Rule 4 still
/// holds — nothing is parsed as an integer: both Mastodon snowflakes and
/// Nextcloud Social nids grow with time and carry no leading zeros, so a
/// longer id is newer, and ids of one length compare as strings. An empty
/// id is older than any other. For a read marker, which only ever moves
/// forward (G15).
[[nodiscard]] bool isNewerId(const QString& a, const QString& b);

/// Rule 5: ISO 8601 with fractional seconds optional, plus Unix seconds as a
/// string (/api/v1/instance/activity keys weeks that way).
[[nodiscard]] std::optional<QDateTime> readDateTime(const QJsonValue& v);

/// Rule 2: Account.avatar may be "" on Nextcloud Social (Person::exportAsLocal
/// falls through to a possibly-empty stored value). Empty means absent, never
/// a failure.
[[nodiscard]] std::optional<QUrl> readUrl(const QJsonValue& v);

/// The address of a picture, a video or an emoji: absent unless it is a web
/// address (see SafeText.h).
[[nodiscard]] std::optional<QUrl> readMediaUrl(const QJsonValue& v);

[[nodiscard]] QString readString(const QJsonValue& v, QString fallback = {});
[[nodiscard]] bool     readBool(const QJsonValue& v, bool fallback = false);
[[nodiscard]] int      readInt(const QJsonValue& v, int fallback = 0);
[[nodiscard]] double   readDouble(const QJsonValue& v, double fallback = 0.0);

/// Rule 2: MediaAttachment.meta is an object, never a list, on Nextcloud
/// Social — but decode defensively against servers that send [].
[[nodiscard]] QJsonObject readObject(const QJsonValue& v);
[[nodiscard]] QJsonArray  readArray(const QJsonValue& v);

/// Rule 1: a malformed entity must never fail its page. Collects successes,
/// counts failures. A timeline page with one bad status shows nineteen.
template <typename T, typename Fn>
[[nodiscard]] QList<T> lossyArray(const QJsonArray& array, Fn&& decode,
                                  int* failures = nullptr)
{
    QList<T> out;
    out.reserve(array.size());
    int bad = 0;
    for (const QJsonValue& element : array) {
        auto result = decode(readObject(element));
        if (result.has_value()) {
            out.push_back(std::move(result.value()));
        } else {
            ++bad;
        }
    }
    if (failures != nullptr) {
        *failures = bad;
    }
    return out;
}

/// The same, for types exposing a static fromJson.
template <typename T>
[[nodiscard]] QList<T> lossyArray(const QJsonArray& array, int* failures = nullptr)
{
    return lossyArray<T>(array, [](const QJsonObject& o) { return T::fromJson(o); },
                         failures);
}

}  // namespace aloha::models
