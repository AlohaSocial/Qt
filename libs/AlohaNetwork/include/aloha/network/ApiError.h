// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 02 §5 — the typed error set, and the presentation rules that go with it.
// Those rules are product rules, not implementation detail.

#include <QString>

#include <chrono>
#include <expected>
#include <optional>

namespace aloha::network {

struct ApiError {
    enum class Kind {
        Transport,     // no reply: DNS, TLS, connection, timeout
        Http,          // a reply with a status the caller did not want
        Decode,        // a 200 whose body could not be understood
        Cancelled,
        RateLimited,   // 429
        Unauthorised,  // 401
        NeedsNextcloud, // the route takes a Nextcloud login, and none is connected
    };

    Kind    kind = Kind::Transport;
    int     httpStatus = 0;
    /// The body's "error" field, verbatim. A 422's message is shown to the
    /// person after a lead-in: the server knows why it refused, and
    /// paraphrasing loses that.
    QString serverMessage;
    /// Nextcloud Social's name for a refusal a person can act on, beside the
    /// English sentence; empty where it gives none.
    QString code;
    std::optional<QString> errorDescription;
    std::optional<std::chrono::seconds> retryAfter;
    /// Nextcloud Social — the post was taken, and waits for a moderator. It
    /// must not be sent again.
    bool heldForReview = false;

    [[nodiscard]] static ApiError transport(QString detail);
    [[nodiscard]] static ApiError http(int status, QString serverMessage = {});
    [[nodiscard]] static ApiError decode(QString detail);
    [[nodiscard]] static ApiError cancelled();
    [[nodiscard]] static ApiError needsNextcloudLogin();

    /// True when retrying the identical request could plausibly succeed.
    /// A 4xx other than 429 is not retryable; a transport failure is.
    [[nodiscard]] bool isRetryable() const;
    /// 03 §5 — a 401 marks the account, pauses its sync and its send queue,
    /// and prompts. It never discards anything.
    [[nodiscard]] bool requiresReauthentication() const;
    /// 03 §2 — a 404 on a route that should exist triggers at most one
    /// API-base re-probe per hour.
    [[nodiscard]] bool suggestsReprobe() const;

    [[nodiscard]] QString toString() const;
};

template <typename T>
using Result = std::expected<T, ApiError>;

}  // namespace aloha::network
