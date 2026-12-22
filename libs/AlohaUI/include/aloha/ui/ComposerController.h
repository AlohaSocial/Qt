// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 — one composer, always a separate window. Ctrl/⌘N from anywhere,
// Ctrl/⌘Return to post.

#include "aloha/network/ApiClient.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/models/ComposerText.h"
#include "aloha/models/Status.h"
#include "aloha/ui/AttachmentModel.h"
#include "aloha/ui/PostJob.h"
#include "aloha/ui/PostingAccounts.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariantList>

namespace aloha::store {
class DraftRepository;
struct Draft;
}

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QUuid>

#include <optional>

namespace aloha::ui {

/// What a reply takes from the post it answers.
struct ReplyTarget {
    QString statusId;
    QString url;          ///< its address, to find it from another server
    QString handle;       ///< its author, as shown: "@bob@other.example"
    QString excerpt;
    QString visibility;
    QString spoiler;      ///< its content warning, taken over
    bool sensitive = false;
    /// Everybody to name: the author first, then who the post names, and
    /// never the person answering.
    QStringList mentions;
};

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
    /// The votes stay hidden until the poll ends.
    Q_PROPERTY(bool pollHideTotals READ pollHideTotals WRITE setPollHideTotals NOTIFY pollChanged)
    /// An edited post's poll keeps the end it had, until another is chosen:
    /// this is that end.
    Q_PROPERTY(QDateTime pollEndsAt READ pollEndsAt NOTIFY pollChanged)
    /// This server leaves the poll of an edited post as it is.
    Q_PROPERTY(bool pollLocked READ pollLocked NOTIFY pollChanged)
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

    // -- Batch 6 -------------------------------------------------------------
    /// G45 — "new" or "edit" (an edit PUTs the post it was opened from).
    Q_PROPERTY(QString mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(QString editingId READ editingId NOTIFY modeChanged)
    /// G47 — the draft this text is kept in, once there is any.
    Q_PROPERTY(QString draftId READ draftId NOTIFY draftsChanged)
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY bodyChanged)
    /// [{id, body, excerpt, spoiler, updated, queued, replyTo, scheduledAt}]
    Q_PROPERTY(QVariantList drafts READ drafts NOTIFY draftsChanged)
    Q_PROPERTY(int outboxCount READ outboxCount NOTIFY draftsChanged)
    /// G49 — the thread's further parts, after the body.
    Q_PROPERTY(QStringList threadParts READ threadParts NOTIFY threadChanged)
    Q_PROPERTY(bool numberThread READ numberThread WRITE setNumberThread NOTIFY threadChanged)
    /// Parts of this thread already posted, when the rest is being written on.
    Q_PROPERTY(int threadPosted READ threadPosted NOTIFY threadChanged)
    /// G46 — [{kind: "account"|"hashtag"|"emoji", insert, label, detail, image}]
    Q_PROPERTY(QVariantList completions READ completions NOTIFY completionsChanged)
    Q_PROPERTY(QString completionToken READ completionToken NOTIFY completionsChanged)
    /// [{shortcode, url, category}]
    Q_PROPERTY(QVariantList customEmojis READ customEmojis NOTIFY customEmojisChanged)
    /// G51 — every language with a two-letter code: [{code, name}], by name.
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    /// G48 — [{id, when, text, mediaCount}]
    Q_PROPERTY(QVariantList scheduledPosts READ scheduledPosts NOTIFY scheduledPostsChanged)
    Q_PROPERTY(bool scheduledLoading READ scheduledLoading NOTIFY scheduledPostsChanged)
    /// G35 — the post this one quotes: {statusId, authorName, excerpt}, or empty.
    Q_PROPERTY(QVariantMap quoting READ quoting NOTIFY quoteChanged)
    /// G35 — who may quote this post: "public", "followers" or "nobody".
    Q_PROPERTY(QString quotePolicy READ quotePolicy WRITE setQuotePolicy NOTIFY quoteChanged)
    /// G56 — Nextcloud Social: who may reply ("everyone", "followers",
    /// "following", "mentioned", "nobody"; "" sends nothing), made with AI,
    /// a place, and posting as a team.
    Q_PROPERTY(QString replyPolicy READ replyPolicy WRITE setReplyPolicy NOTIFY extrasChanged)
    Q_PROPERTY(bool aiGenerated READ aiGenerated WRITE setAiGenerated NOTIFY extrasChanged)
    Q_PROPERTY(QVariantMap place READ place WRITE setPlace NOTIFY extrasChanged)
    Q_PROPERTY(QString postAs READ postAs WRITE setPostAs NOTIFY extrasChanged)
    /// Who this post goes out as: {id, handle, name, avatar, nextcloud}. What
    /// is being written stays with the account it was started for, whichever
    /// is shown meanwhile.
    Q_PROPERTY(QVariantMap author READ author NOTIFY authorChanged)
    /// False while the post belongs to another account than the one shown.
    Q_PROPERTY(bool authorIsShown READ authorIsShown NOTIFY authorChanged)
    /// Everybody it could go out as: [{id, handle, name, avatar}].
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountsChanged)
    /// Why it has to stay with its author; empty when it can move.
    Q_PROPERTY(QString accountProblem READ accountProblem NOTIFY bodyChanged)
    /// The other server is being asked for the post this one answers.
    Q_PROPERTY(bool switchingAccount READ switchingAccount NOTIFY authorChanged)
    /// The team accounts of the author's Nextcloud they may post as:
    /// [{handle, name, avatar}].
    Q_PROPERTY(QVariantList teams READ teams NOTIFY teamsChanged)

public:
    explicit ComposerController(network::ApiClient* client = nullptr,
                                QObject* parent = nullptr);
    /// The session owns the per-account client and hands it over once it
    /// exists, so the composer is never bound to a stale one.
    void setClient(network::ApiClient*);
    /// Everybody who can post from here. Not owned.
    void setAccounts(PostingAccounts*);
    /// The account the session shows now. An empty composer becomes its;
    /// one with something in it keeps its author.
    void setAccount(const PostingAccount&);
    /// The account was signed out: what was being written as it goes too.
    void forgetAccount(const QString& id);
    [[nodiscard]] QVariantMap author() const;
    [[nodiscard]] QVariantList accounts() const;
    [[nodiscard]] QString accountProblem() const;
    [[nodiscard]] bool switchingAccount() const { return switching_; }
    [[nodiscard]] QVariantList teams() const { return teams_; }
    /// Moves the post to another account: what it answers or quotes is found
    /// on that account's server first, its pictures are sent there again,
    /// and that server's limits apply. When something can't be found from
    /// there, the post stays where it was and accountError says so.
    Q_INVOKABLE void postFrom(const QString& accountId);
    /// Asks which teams the author may post as.
    Q_INVOKABLE void loadTeams();
    [[nodiscard]] QString authorId() const { return author_.id; }
    [[nodiscard]] bool authorIsShown() const { return author_.id == shown_.id; }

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
    [[nodiscard]] bool pollHideTotals() const { return pollHideTotals_; }
    void setPollHideTotals(bool);
    [[nodiscard]] QDateTime pollEndsAt() const { return pollEndsAt_; }
    [[nodiscard]] bool pollLocked() const
    {
        return !editingId_.isEmpty() && author_.capabilities.isNextcloudSocial();
    }
    [[nodiscard]] int maxPollOptions() const { return limits_.maxPollOptions; }
    [[nodiscard]] int maxPollOptionCharacters() const
    {
        return limits_.maxPollCharactersPerOption;
    }
    /// The person's choice of how long it runs, from now.
    Q_INVOKABLE void choosePollDuration(int seconds);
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

    // -- Batch 6 -------------------------------------------------------------
    [[nodiscard]] QString mode() const { return editingId_.isEmpty() ? QStringLiteral("new")
                                                                     : QStringLiteral("edit"); }
    [[nodiscard]] QString editingId() const { return editingId_; }
    [[nodiscard]] QString draftId() const { return draftId_; }
    [[nodiscard]] bool hasContent() const;
    [[nodiscard]] QVariantList drafts() const;
    [[nodiscard]] int outboxCount() const;
    [[nodiscard]] QStringList threadParts() const { return threadParts_; }
    [[nodiscard]] int threadPosted() const { return threadPosted_; }
    [[nodiscard]] bool numberThread() const { return numberThread_; }
    void setNumberThread(bool);
    [[nodiscard]] QVariantList completions() const { return completions_; }
    [[nodiscard]] QString completionToken() const { return completionToken_; }
    [[nodiscard]] QVariantList customEmojis() const { return customEmojis_; }
    [[nodiscard]] static QVariantList languages();
    [[nodiscard]] QVariantList scheduledPosts() const { return scheduled_; }
    [[nodiscard]] bool scheduledLoading() const { return scheduledLoading_; }

    /// The session hands over the drafts store and whose drafts to keep.
    void setDrafts(store::DraftRepository*, const QString& accountId);
    /// G82 — what a new post starts as.
    void setDefaults(const QString& visibility, const QString& language, bool sensitive);

    /// G45 — open the composer on one's own post: its source text, its
    /// media with their descriptions, its poll. Posting PUTs it.
    Q_INVOKABLE void beginEdit(const QString& statusId);
    /// G45 — delete the post (keeping its media) and write it again: the
    /// composer opens with what it said. Emits `redrafted(statusId)` so the
    /// lists drop it.
    Q_INVOKABLE void redraft(const QString& statusId);

    /// G47 — keep what is written as a draft now (also done every 2 s).
    Q_INVOKABLE void saveDraft();
    Q_INVOKABLE void openDraft(const QString& id);
    Q_INVOKABLE void deleteDraft(const QString& id);
    /// Throws the current text away, and its draft with it.
    Q_INVOKABLE void discard();
    /// Sends every queued draft, oldest first, each with its own key.
    Q_INVOKABLE void sendOutbox();

    /// G49
    Q_INVOKABLE void addThreadPart();
    Q_INVOKABLE void removeThreadPart(int index);
    Q_INVOKABLE void setThreadPart(int index, const QString& text);

    /// G46 — suggestions for the word at the caret: "@ali", "#foto", ":bl".
    Q_INVOKABLE void complete(const QString& token);
    Q_INVOKABLE void clearCompletions();
    /// Replaces the last occurrence of `token` before `cursor` with
    /// `replacement` + a space; returns the new caret position.
    Q_INVOKABLE int applyCompletion(const QString& token, const QString& replacement, int cursor);
    Q_INVOKABLE void loadCustomEmojis();

    /// G48
    [[nodiscard]] QVariantMap quoting() const { return quoting_; }
    [[nodiscard]] QString quotePolicy() const { return quotePolicy_; }
    void setQuotePolicy(const QString&);
    /// G35 — a new post quoting `statusId`; opens the composer.
    Q_INVOKABLE void quote(const QString& statusId, const QString& authorName, const QString& excerpt,
                           const QString& url = {});
    Q_INVOKABLE void clearQuote();
    [[nodiscard]] QString replyPolicy() const { return replyPolicy_; }
    void setReplyPolicy(const QString&);
    [[nodiscard]] bool aiGenerated() const { return aiGenerated_; }
    void setAiGenerated(bool);
    [[nodiscard]] QVariantMap place() const { return place_; }
    void setPlace(const QVariantMap&);
    [[nodiscard]] QString postAs() const { return postAs_; }
    void setPostAs(const QString&);
    /// G56 — a GIF from the server's pack, by its slug, as an attachment.
    Q_INVOKABLE void attachGif(const QString& slug, const QString& title);

    Q_INVOKABLE void refreshScheduled();
    Q_INVOKABLE void rescheduleScheduled(const QString& id, const QDateTime& when);
    Q_INVOKABLE void cancelScheduled(const QString& id);
    Q_INVOKABLE void postScheduledNow(const QString& id);

    /// G52 — an image (or image files) on the clipboard becomes an
    /// attachment. False when there is none, so the text field pastes text.
    Q_INVOKABLE bool pasteFromClipboard();
    /// G51 — where a rendered text card is saved before it is attached.
    Q_INVOKABLE QUrl temporaryImageUrl() const;

    /// Clears the way for another post: what is there is kept as a draft,
    /// which is said, and an edit is left without touching the published
    /// post. False, with nothing changed, while a post is being sent.
    bool setAside();
    /// A new post that starts with `text`, seen by `visibility` (the
    /// account's own choice when empty). Opens the composer.
    Q_INVOKABLE bool compose(const QString& text, const QString& visibility = {});
    /// The composer was closed: an empty one forgets whom it answered or
    /// quoted, and the draft it had been.
    Q_INVOKABLE void leave();
    /// `text` instead of the mentions, when something was written already.
    bool reply(const ReplyTarget&, const QString& text = {});

    Q_INVOKABLE void reset();
    Q_INVOKABLE void replyTo(const QString& statusId, const QString& handle,
                             const QString& excerpt, const QString& parentVisibility);
    Q_INVOKABLE void post();

    /// 0 for public to 3 for direct: an answer never ranks below its post.
    [[nodiscard]] static int visibilityRank(const QString&);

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
    void modeChanged();
    void draftsChanged();
    void threadChanged();
    void completionsChanged();
    void customEmojisChanged();
    void scheduledPostsChanged();
    /// G45 — the server's new version of an edited post.
    void edited(const QString& statusId, const QJsonObject& status);
    /// G45 — the original of a redraft is gone.
    void redrafted(const QString& statusId);
    /// G47 — the post could not reach the server and waits in the outbox.
    void queued();
    void outboxSent(int count, const QString& accountId);
    /// The server keeps the post until a moderator has looked at it: it is
    /// neither shown nor to be sent again.
    void held(const QString& message);
    /// A post went out without the composer: a scheduled one sent now.
    void sentElsewhere(const QString& accountId);
    /// The composer should open (an edit, a redraft, a draft reopened).
    void openRequested();
    void notice(const QString& message);
    void quoteChanged();
    void extrasChanged();
    void authorChanged();
    void accountsChanged();
    void teamsChanged();
    void accountError(const QString& reason);

private:
    /// Goes on with moving the post once the other server's ids are known.
    void moveTo(const PostingAccount&, const QString& replyId, const QString& quoteId);
    bool switching_ = false;
    int switchRequest_ = 0;
    QVariantList teams_;
    QString teamsOf_;

    void adopt(const PostingAccount&);
    /// Something in it that belongs to its author.
    [[nodiscard]] bool inUse() const;
    /// Whose draft this is.
    [[nodiscard]] QString draftOwner() const
    {
        return author_.id.isEmpty() ? draftAccount_ : author_.id;
    }
    /// The client lists and changes of the shown account go through.
    [[nodiscard]] network::ApiClient* shownClient() const
    {
        return shown_.client != nullptr ? shown_.client : client_;
    }

    /// Who the reply may be seen by at most, from the post it answers.
    QString replyFloor_;
    QString replyToUrl_;
    /// What the app wrote itself — mentions, a warning taken over. It is no
    /// reason to keep a draft.
    QString givenBody_;
    QString givenSpoiler_;
    /// An edit as it was opened, to see whether anything has changed.
    std::optional<QJsonObject> opened_;
    [[nodiscard]] QJsonObject editState() const;

    PostingAccounts* accounts_ = nullptr;
    PostingAccount shown_;
    PostingAccount author_;
    QPointer<PostJob> job_;
    void setPosting(bool, const QString& error = {});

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
    bool pollHideTotals_ = false;
    QDateTime pollEndsAt_;
    /// The answer to an older request for a post to edit is dropped.
    int editRequest_ = 0;
    QString openedQuotePolicy_;

    QString   language_;
    QDateTime scheduledAt_;

    /// 07 §7 — Mastodon refuses anything under five minutes out, and so does
    /// Nextcloud Social's ScheduledStatusApiController. Checked here so the
    /// person is told before the post is written rather than after.
    static constexpr int kMinScheduleSeconds = 5 * 60;

    // -- Batch 6 -------------------------------------------------------------
    void sendPost();
    void sendEdit();
    /// Removes the pictures made here that no draft and no post being
    /// written needs any more.
    void tidyMedia() const;
    /// Where a new post's job ends.
    void settlePost(PostJob*, PostJob::Outcome, bool wasScheduled, const QDateTime& when);
    void sendNextWaiting(const QString& accountId);
    void fill(const store::Draft&);
    /// A post of the shown account as the draft it would be written from.
    [[nodiscard]] store::Draft draftOf(const QJsonObject& status, const QJsonObject& source) const;
    /// The content changed: what is sent next is another post than any sent
    /// before, so it gets a key of its own.
    void renewKey();
    void extraTouched();
    /// True, and says so, while the outbox is sending that very draft.
    [[nodiscard]] bool refuseWhileSending(const QString& draftId);
    [[nodiscard]] QJsonObject pollPayload() const;
    /// The text of one part as it will be sent, for counting.
    [[nodiscard]] QString sentText(int part) const;
    [[nodiscard]] store::Draft toDraft() const;
    void scheduleAutosave();

    store::DraftRepository* draftStore_ = nullptr;
    QString draftAccount_;
    QString draftId_;
    QString editingId_;
    QStringList threadParts_;
    bool numberThread_ = true;
    /// How many parts of this thread are on the server already.
    int threadPosted_ = 0;
    QVariantList completions_;
    QString completionToken_;
    int completionGeneration_ = 0;
    QVariantList customEmojis_;
    bool customEmojisLoaded_ = false;
    /// A ":" word typed before the server's emoji list arrived.
    QString pendingEmojiToken_;
    QVariantList scheduled_;
    bool scheduledLoading_ = false;
    struct OutboxRun {
        int sent = 0;
        /// Each waiting post is tried once per run.
        QSet<QString> tried;
        QString sending;
        QPointer<PostJob> job;
    };
    /// One run per account, so one account's trouble holds up nobody else's.
    QHash<QString, OutboxRun> outboxRuns_;
    QTimer autosave_;
    QString defaultVisibility_ = QStringLiteral("public");
    QVariantMap quoting_;
    QString quotePolicy_ = QStringLiteral("public");
    QString replyPolicy_;
    bool aiGenerated_ = false;
    QVariantMap place_;
    QString postAs_;
    QString defaultLanguage_;
    bool defaultSensitive_ = false;
};

}  // namespace aloha::ui
