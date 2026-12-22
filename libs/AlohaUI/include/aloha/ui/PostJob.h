// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 §5 — sending one post, or a whole thread, from a stored draft. The
// composer and the outbox both go through here, so what a waiting post says
// is what the composer would have sent.
//
// The draft is the state: after every part that arrives it holds only what
// is still to be sent, with the key and the reply that belong to it. Saved
// at that moment, a thread can stop anywhere — no network, a refusal, the
// app closed — and go on later without repeating or losing a part.

#include "aloha/network/ApiClient.h"
#include "aloha/store/DraftRepository.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>

namespace aloha::ui {

/// The text of part `index` (from 0) of `total` as it is sent: its number
/// when the thread is numbered, and the hashtag that marks a post made with
/// AI, which is how Nextcloud Social knows one.
[[nodiscard]] QString postText(const QString& text, int index, int total, bool numbered,
                               bool madeWithAi);

/// The draft's words, part by part; empty parts are left out.
[[nodiscard]] QStringList draftParts(const store::Draft&);
/// How many parts of its thread are on the server already.
[[nodiscard]] int partsPosted(const store::Draft&);

/// The body of POST /api/v1/statuses for the draft's next part.
[[nodiscard]] QJsonObject postPayload(const store::Draft&);
/// The Idempotency-Key that part is sent with: the draft's own for the first
/// part of a thread, and one of its own for each further part.
[[nodiscard]] QString postKey(const store::Draft&);
/// The draft once its next part is on the server as `postedId`: what is
/// left, answering that part. Empty words when nothing is left.
[[nodiscard]] store::Draft draftAfterPart(const store::Draft&, const QString& postedId);

class PostJob : public QObject {
    Q_OBJECT

public:
    enum class Outcome {
        Sent,
        Offline,   ///< the server could not be reached
        Later,     ///< reached, but not now: busy, or the sign-in has expired
        Held,      ///< kept by the server until a moderator has looked at it
        Refused,
    };
    Q_ENUM(Outcome)

    /// Sends through `client`, whatever account is shown meanwhile.
    PostJob(network::ApiClient* client, const store::Draft& draft, QObject* parent);

    void start();
    /// What has not been sent.
    [[nodiscard]] const store::Draft& draft() const { return draft_; }
    /// False once every part has arrived.
    [[nodiscard]] bool hasRest() const { return hasRest_; }
    [[nodiscard]] QString firstId() const { return firstId_; }
    [[nodiscard]] int sentParts() const { return sent_; }
    [[nodiscard]] int totalParts() const { return total_; }
    [[nodiscard]] QString reason() const { return reason_; }

Q_SIGNALS:
    /// A part arrived and more follow; draft() is what is left.
    void partSent();
    /// Once, at the end. The job deletes itself afterwards.
    void finished(PostJob::Outcome);

private:
    void sendNext();
    void finish(Outcome);

    QPointer<network::ApiClient> client_;
    store::Draft draft_;
    QString firstId_;
    QString reason_;
    int sent_ = 0;
    int total_ = 1;
    bool hasRest_ = true;
};

}  // namespace aloha::ui
