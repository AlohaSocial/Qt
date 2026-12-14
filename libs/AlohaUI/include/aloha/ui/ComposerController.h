// SPDX-License-Identifier: MIT
#pragma once

// 07 — one composer, always a separate window. Ctrl/⌘N from anywhere,
// Ctrl/⌘Return to post.

#include "aloha/network/ApiClient.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/models/ComposerText.h"
#include "aloha/models/Status.h"
#include "aloha/ui/AttachmentModel.h"

#include <QDateTime>
#include <QObject>
#include <QUuid>

namespace aloha::ui {

class ComposerController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString body READ body WRITE setBody NOTIFY bodyChanged)
    Q_PROPERTY(QString spoilerText READ spoilerText WRITE setSpoilerText
                   NOTIFY spoilerChanged)
    Q_PROPERTY(bool contentWarning READ contentWarning WRITE setContentWarning
                   NOTIFY spoilerChanged)
    Q_PROPERTY(QString visibility READ visibility WRITE setVisibility
                   NOTIFY visibilityChanged)
    Q_PROPERTY(bool sensitive READ sensitive WRITE setSensitive NOTIFY sensitiveChanged)
    Q_PROPERTY(int characterCount READ characterCount NOTIFY bodyChanged)
    Q_PROPERTY(int characterLimit READ characterLimit NOTIFY limitsChanged)
    Q_PROPERTY(int remaining READ remaining NOTIFY bodyChanged)
    Q_PROPERTY(bool overLimit READ overLimit NOTIFY bodyChanged)
    Q_PROPERTY(bool canPost READ canPost NOTIFY bodyChanged)
    Q_PROPERTY(QStringList pendingGames READ pendingGames NOTIFY bodyChanged)
    Q_PROPERTY(bool posting READ posting NOTIFY postingChanged)
    Q_PROPERTY(QString error READ error NOTIFY postingChanged)
    Q_PROPERTY(bool replying READ replying NOTIFY replyChanged)
    Q_PROPERTY(QString replyToHandle READ replyToHandle NOTIFY replyChanged)
    Q_PROPERTY(QString replyToExcerpt READ replyToExcerpt NOTIFY replyChanged)
    Q_PROPERTY(bool visibilityClamped READ visibilityClamped NOTIFY replyChanged)

    // -- Media. 07 §4. -------------------------------------------------------
    Q_PROPERTY(AttachmentModel* attachments READ attachments CONSTANT)
    Q_PROPERTY(bool canAttach READ canAttach NOTIFY bodyChanged)
    /// 07 §4 — the pre-post warning fires when an attachment has no
    /// description. It cannot write one; it can stop it being forgotten.
    Q_PROPERTY(int missingAltText READ missingAltText NOTIFY bodyChanged)

    // -- Polls. 07 §3. -------------------------------------------------------
    Q_PROPERTY(bool pollEnabled READ pollEnabled WRITE setPollEnabled NOTIFY pollChanged)
    Q_PROPERTY(QStringList pollOptions READ pollOptions NOTIFY pollChanged)
    Q_PROPERTY(bool pollMultiple READ pollMultiple WRITE setPollMultiple
                   NOTIFY pollChanged)
    Q_PROPERTY(int pollExpiresIn READ pollExpiresIn WRITE setPollExpiresIn
                   NOTIFY pollChanged)
    Q_PROPERTY(int maxPollOptions READ maxPollOptions NOTIFY limitsChanged)
    Q_PROPERTY(int maxPollOptionCharacters READ maxPollOptionCharacters
                   NOTIFY limitsChanged)

    // -- Language and scheduling. 07 §5, §7. ---------------------------------
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QDateTime scheduledAt READ scheduledAt WRITE setScheduledAt
                   NOTIFY scheduledChanged)
    Q_PROPERTY(bool scheduled READ scheduled NOTIFY scheduledChanged)
    Q_PROPERTY(QString scheduleProblem READ scheduleProblem NOTIFY scheduledChanged)
    /// Why canPost is false, for the button's tooltip. Empty when it is true.
    Q_PROPERTY(QString blockedReason READ blockedReason NOTIFY bodyChanged)

public:
    explicit ComposerController(network::ApiClient* client = nullptr,
                                QObject* parent = nullptr);
    /// The session owns the per-account client and hands it over once it
    /// exists, so the composer is never bound to a stale one.
    void setClient(network::ApiClient*);

    [[nodiscard]] QString body() const { return body_; }
    void setBody(const QString&);
    [[nodiscard]] QString spoilerText() const { return spoiler_; }
    void setSpoilerText(const QString&);
    [[nodiscard]] bool contentWarning() const { return contentWarning_; }
    void setContentWarning(bool);
    [[nodiscard]] QString visibility() const { return visibility_; }
    void setVisibility(const QString&);
    [[nodiscard]] bool sensitive() const { return sensitive_; }
    void setSensitive(bool);

    [[nodiscard]] int characterCount() const;
    [[nodiscard]] int characterLimit() const { return limits_.maxCharacters; }
    [[nodiscard]] int remaining() const { return characterLimit() - characterCount(); }
    [[nodiscard]] bool overLimit() const { return remaining() < 0; }
    [[nodiscard]] bool canPost() const;
    [[nodiscard]] QStringList pendingGames() const;
    [[nodiscard]] bool posting() const { return posting_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool replying() const { return !replyToId_.isEmpty(); }
    [[nodiscard]] QString replyToHandle() const { return replyToHandle_; }
    [[nodiscard]] QString replyToExcerpt() const { return replyToExcerpt_; }
    /// 07 §3 — a reply cannot be less restrictive than the post it replies to;
    /// the picker clamps and says why.
    [[nodiscard]] bool visibilityClamped() const { return visibilityClamped_; }

    void setLimits(const models::ServerLimits&);
    void setSignedIn(bool);
    /// The session owns the uploader for the same reason it owns the client.
    void setUploader(network::MediaUploader*);

    [[nodiscard]] AttachmentModel* attachments() { return attachments_; }
    [[nodiscard]] bool canAttach() const;
    [[nodiscard]] int missingAltText() const;

    [[nodiscard]] bool pollEnabled() const { return pollEnabled_; }
    void setPollEnabled(bool);
    [[nodiscard]] QStringList pollOptions() const { return pollOptions_; }
    [[nodiscard]] bool pollMultiple() const { return pollMultiple_; }
    void setPollMultiple(bool);
    /// Seconds. Clamped to the server's own bounds — 02 §3.
    [[nodiscard]] int pollExpiresIn() const { return pollExpiresIn_; }
    void setPollExpiresIn(int);
    [[nodiscard]] int maxPollOptions() const { return limits_.maxPollOptions; }
    [[nodiscard]] int maxPollOptionCharacters() const
    {
        return limits_.maxPollCharactersPerOption;
    }
    Q_INVOKABLE void addPollOption();
    Q_INVOKABLE void removePollOption(int index);
    Q_INVOKABLE void setPollOption(int index, const QString& text);

    [[nodiscard]] QString language() const { return language_; }
    void setLanguage(const QString&);
    [[nodiscard]] QDateTime scheduledAt() const { return scheduledAt_; }
    void setScheduledAt(const QDateTime&);
    [[nodiscard]] bool scheduled() const { return scheduledAt_.isValid(); }
    /// Empty when the chosen time is acceptable; otherwise why it is not.
    [[nodiscard]] QString scheduleProblem() const;
    Q_INVOKABLE void clearSchedule();
    [[nodiscard]] QString blockedReason() const;

    /// 07 §5 — exposed so the payload can be asserted without a server.
    [[nodiscard]] QJsonObject buildPayload() const;

    Q_INVOKABLE void reset();
    Q_INVOKABLE void replyTo(const QString& statusId, const QString& handle,
                             const QString& excerpt, const QString& parentVisibility);
    Q_INVOKABLE void post();

Q_SIGNALS:
    void bodyChanged();
    void spoilerChanged();
    void visibilityChanged();
    void sensitiveChanged();
    void limitsChanged();
    void postingChanged();
    void replyChanged();
    void pollChanged();
    void languageChanged();
    void scheduledChanged();
    void posted(const QString& statusId);
    /// 07 §7 — a scheduled post does not appear in a timeline, so the
    /// confirmation has to say where it went.
    void scheduledPostCreated(const QString& scheduledId, const QDateTime& when);
    void attachmentRejected(const QString& reason);

private:
    void setPosting(bool, const QString& error = {});
    [[nodiscard]] static int visibilityRank(const QString&);

    network::ApiClient* client_ = nullptr;
    network::MediaUploader* uploader_ = nullptr;
    AttachmentModel* attachments_ = nullptr;
    models::ServerLimits limits_;
    QString body_;
    QString spoiler_;
    QString visibility_ = QStringLiteral("public");
    QString replyToId_;
    QString replyToHandle_;
    QString replyToExcerpt_;
    QString error_;
    /// 07 §5 — generated when the composer opens and regenerated only when
    /// content changes. This is what makes retry-on-timeout safe, and it is
    /// not optional.
    QString idempotencyKey_;
    bool contentWarning_ = false;
    bool sensitive_ = false;
    bool posting_ = false;
    bool signedIn_ = false;
    bool visibilityClamped_ = false;

    QStringList pollOptions_{QString(), QString()};
    /// 07 §3 — 24 hours, which is what the web app defaults to.
    int  pollExpiresIn_ = 24 * 60 * 60;
    bool pollEnabled_  = false;
    bool pollMultiple_ = false;

    QString   language_;
    QDateTime scheduledAt_;

    /// 07 §7 — Mastodon refuses anything under five minutes out, and so does
    /// Nextcloud Social's ScheduledStatusApiController. Checked here so the
    /// person is told before the post is written rather than after.
    static constexpr int kMinScheduleSeconds = 5 * 60;
};

}  // namespace aloha::ui
