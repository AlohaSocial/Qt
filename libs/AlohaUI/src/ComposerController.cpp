// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ComposerController.h"

#include "aloha/store/DraftRepository.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>

#include <algorithm>

namespace aloha::ui {

ComposerController::ComposerController(network::ApiClient* client, QObject* parent)
    : QObject(parent), client_(client),
      attachments_(new AttachmentModel(nullptr, this)),
      idempotencyKey_(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    // 07 §5 — the key covers the whole post, so anything that changes what
    // would be sent regenerates it. Attaching a photo makes a different post.
    connect(attachments_, &AttachmentModel::countChanged, this, [this] {
        renewKey();
        Q_EMIT bodyChanged();
    });
    connect(attachments_, &AttachmentModel::rejected, this,
            [this](const QString& reason) { Q_EMIT attachmentRejected(reason); });

    // 07 §5 — a post carries the language it was written in. The system's is
    // the only honest default; the picker overrides it.
    language_ = QLocale().name().left(2);

    // G47 — what is written is kept as a draft 2 s after the last change.
    autosave_.setSingleShot(true);
    autosave_.setInterval(2000);
    connect(&autosave_, &QTimer::timeout, this, &ComposerController::saveDraft);
    for (auto signal : {&ComposerController::bodyChanged, &ComposerController::spoilerChanged,
                        &ComposerController::visibilityChanged, &ComposerController::pollChanged,
                        &ComposerController::languageChanged, &ComposerController::scheduledChanged}) {
        connect(this, signal, this, &ComposerController::scheduleAutosave);
    }
}

void ComposerController::setUploader(network::MediaUploader* uploader)
{
    uploader_ = uploader;
    // The model is re-pointed rather than replaced: `attachments` is a
    // CONSTANT property, so every QML binding holds this exact object and a
    // swap would leave them all pointing at a deleted one. The model empties
    // its own tray when the uploader changes.
    attachments_->setUploader(uploader);
    attachments_->setMaxAttachments(limits_.maxMediaAttachments);
    if (uploader_ != nullptr) {
        uploader_->setLimits(limits_);
    }
    Q_EMIT bodyChanged();
}

void ComposerController::setClient(network::ApiClient* client)
{
    client_ = client;
}

void ComposerController::setAccounts(PostingAccounts* accounts)
{
    accounts_ = accounts;
    connect(accounts_, &PostingAccounts::changed, this, &ComposerController::accountsChanged);
    Q_EMIT accountsChanged();
}

QVariantMap ComposerController::author() const
{
    return {{QStringLiteral("id"), author_.id},
            {QStringLiteral("handle"), author_.handle},
            {QStringLiteral("name"), author_.name},
            {QStringLiteral("avatar"), author_.avatar},
            {QStringLiteral("nextcloud"), author_.capabilities.isNextcloudSocial()}};
}

bool ComposerController::inUse() const
{
    return posting_ || hasContent() || !editingId_.isEmpty() || !replyToId_.isEmpty()
        || !quoting_.isEmpty();
}

void ComposerController::setAccount(const PostingAccount& account)
{
    const bool another = shown_.id != account.id;
    shown_ = account;
    draftAccount_ = account.id;
    if (another) {
        scheduled_.clear();
        scheduledLoading_ = false;
        Q_EMIT scheduledPostsChanged();
    }
    if (author_.id == account.id) {
        adopt(account);
    } else if (!inUse()) {
        reset();
    } else {
        saveDraft();
        Q_EMIT authorChanged();
    }
    Q_EMIT draftsChanged();
}

void ComposerController::adopt(const PostingAccount& account)
{
    const bool another = author_.id != account.id;
    author_ = account;
    client_ = account.client;
    signedIn_ = account.signedIn;
    if (uploader_ != account.uploader) {
        setUploader(account.uploader);
    }
    setLimits(account.capabilities.limits);
    if (another) {
        // The other server has emoji of its own.
        customEmojis_.clear();
        customEmojisLoaded_ = false;
        teams_.clear();
        teamsOf_.clear();
        Q_EMIT teamsChanged();
        clearCompletions();
        Q_EMIT customEmojisChanged();
    }
    setDefaults(account.visibility, account.language, account.sensitive);
    Q_EMIT authorChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::forgetAccount(const QString& id)
{
    if (const auto run = outboxRuns_.take(id); run.job != nullptr) {
        delete run.job;
    }
    if (author_.id != id) {
        return;
    }
    delete job_;
    posting_ = false;
    draftId_.clear();
    author_ = {};
    client_ = nullptr;
    reset();
}

void ComposerController::setBody(const QString& value)
{
    if (body_ == value) {
        return;
    }
    body_ = value;
    // The key is regenerated only when content changes, so a retry of the
    // same post reuses it and cannot double-post.
    renewKey();
    Q_EMIT bodyChanged();
}

void ComposerController::renewKey()
{
    idempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
}

void ComposerController::setSpoilerText(const QString& value)
{
    if (spoiler_ == value) {
        return;
    }
    spoiler_ = value;
    renewKey();
    Q_EMIT spoilerChanged();
    Q_EMIT bodyChanged();   // the spoiler counts against the same budget
}

void ComposerController::setContentWarning(bool value)
{
    if (contentWarning_ == value) {
        return;
    }
    contentWarning_ = value;
    renewKey();
    if (!value) {
        spoiler_.clear();
    } else {
        // 07 §3 — sensitive is set automatically when a CW is present.
        sensitive_ = true;
        Q_EMIT sensitiveChanged();
    }
    Q_EMIT spoilerChanged();
    Q_EMIT bodyChanged();
}

int ComposerController::visibilityRank(const QString& v)
{
    // Ordered least to most restrictive.
    static const QStringList order{QStringLiteral("public"), QStringLiteral("unlisted"),
                                   QStringLiteral("private"), QStringLiteral("direct")};
    const int index = static_cast<int>(order.indexOf(v));
    return index < 0 ? 0 : index;
}

void ComposerController::setVisibility(const QString& value)
{
    QString wanted = value;
    // A reply cannot be less restrictive than the post it replies to.
    if (replying() && visibilityRank(wanted) < visibilityRank(replyFloor_)) {
        wanted = replyFloor_;
        if (!visibilityClamped_) {
            visibilityClamped_ = true;
            Q_EMIT replyChanged();
        }
    }
    if (visibility_ == wanted) {
        return;
    }
    visibility_ = wanted;
    renewKey();
    Q_EMIT visibilityChanged();
}

void ComposerController::setSensitive(bool value)
{
    if (sensitive_ == value) {
        return;
    }
    sensitive_ = value;
    renewKey();
    Q_EMIT sensitiveChanged();
}

void ComposerController::setLimits(const models::ServerLimits& limits)
{
    limits_ = limits;
    if (attachments_ != nullptr) {
        attachments_->setMaxAttachments(limits_.maxMediaAttachments);
    }
    if (uploader_ != nullptr) {
        uploader_->setLimits(limits_);
    }
    // 02 §3 — the poll bounds are the server's, and a value carried over
    // from a previous server may now be out of range.
    setPollExpiresIn(pollExpiresIn_);
    while (pollOptions_.size() > limits_.maxPollOptions) {
        pollOptions_.removeLast();
    }
    Q_EMIT pollChanged();
    Q_EMIT limitsChanged();
    Q_EMIT bodyChanged();
}

bool ComposerController::canAttach() const
{
    // 07 §3 — a poll and media are mutually exclusive on Mastodon's API and
    // on Nextcloud Social's, so the tray closes when a poll is open rather
    // than letting the person build a post the server will refuse.
    return signedIn_ && uploader_ != nullptr && !pollEnabled_
        && attachments_ != nullptr && !attachments_->isFull();
}

int ComposerController::missingAltText() const
{
    return attachments_ == nullptr ? 0 : attachments_->missingDescriptions();
}

// ---- Polls. 07 §3. --------------------------------------------------------

void ComposerController::setPollEnabled(bool value)
{
    if (pollEnabled_ == value) {
        return;
    }
    pollEnabled_ = value;
    renewKey();
    if (pollEnabled_ && attachments_ != nullptr) {
        // Opening a poll discards nothing silently: the tray is emptied and
        // the uploads cancelled, because the two cannot travel together.
        attachments_->clear();
    }
    if (!pollEnabled_) {
        pollOptions_ = {QString(), QString()};
        pollMultiple_ = false;
        pollHideTotals_ = false;
        pollEndsAt_ = {};
    }
    Q_EMIT pollChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::setPollMultiple(bool value)
{
    if (pollMultiple_ == value) {
        return;
    }
    pollMultiple_ = value;
    renewKey();
    Q_EMIT pollChanged();
}

void ComposerController::setPollHideTotals(bool value)
{
    if (pollHideTotals_ != value) {
        pollHideTotals_ = value;
        renewKey();
        Q_EMIT pollChanged();
        Q_EMIT bodyChanged();
    }
}

void ComposerController::choosePollDuration(int seconds)
{
    pollEndsAt_ = {};
    setPollExpiresIn(seconds);
    renewKey();
    Q_EMIT pollChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::setPollExpiresIn(int seconds)
{
    const int clamped =
        std::clamp(seconds, limits_.minPollExpiration, limits_.maxPollExpiration);
    if (pollExpiresIn_ == clamped) {
        return;
    }
    pollExpiresIn_ = clamped;
    renewKey();
    Q_EMIT pollChanged();
}

void ComposerController::addPollOption()
{
    if (pollOptions_.size() >= limits_.maxPollOptions) {
        return;
    }
    pollOptions_.append(QString());
    renewKey();
    Q_EMIT pollChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::removePollOption(int index)
{
    // Two is the floor: a poll with one answer is not a poll.
    if (index < 0 || index >= pollOptions_.size() || pollOptions_.size() <= 2) {
        return;
    }
    pollOptions_.removeAt(index);
    renewKey();
    Q_EMIT pollChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::setPollOption(int index, const QString& text)
{
    if (index < 0 || index >= pollOptions_.size()) {
        return;
    }
    // Truncated rather than refused: the server would refuse the whole post
    // over one long option, and the field shows its own counter.
    const QString clipped = text.left(limits_.maxPollCharactersPerOption);
    if (pollOptions_.at(index) == clipped) {
        return;
    }
    pollOptions_[index] = clipped;
    renewKey();
    Q_EMIT pollChanged();
    Q_EMIT bodyChanged();
}

// ---- Language and scheduling. 07 §5, §7. ----------------------------------

void ComposerController::setLanguage(const QString& value)
{
    const QString narrowed = value.left(2).toLower();
    if (language_ == narrowed) {
        return;
    }
    language_ = narrowed;
    renewKey();
    Q_EMIT languageChanged();
}

void ComposerController::setScheduledAt(const QDateTime& when)
{
    if (scheduledAt_ == when) {
        return;
    }
    scheduledAt_ = when;
    renewKey();
    Q_EMIT scheduledChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::clearSchedule() { setScheduledAt({}); }

QString ComposerController::scheduleProblem() const
{
    if (!scheduledAt_.isValid()) {
        return {};
    }
    const qint64 secondsOut =
        QDateTime::currentDateTimeUtc().secsTo(scheduledAt_.toUTC());
    if (secondsOut < kMinScheduleSeconds) {
        return tr("A scheduled post has to be at least five minutes away.");
    }
    return {};
}

void ComposerController::setSignedIn(bool value)
{
    signedIn_ = value;
    Q_EMIT bodyChanged();
}

int ComposerController::characterCount() const
{
    return models::ComposerText::characterCount(
        sentText(0), contentWarning_ ? spoiler_ : QString(), limits_);
}

QStringList ComposerController::pendingGames() const
{
    return models::ComposerText::pendingGames(body_);
}

bool ComposerController::canPost() const
{
    return blockedReason().isEmpty();
}

QString ComposerController::blockedReason() const
{
    if (!signedIn_ || client_ == nullptr) {
        return tr("Sign in to post.");
    }
    if (switching_) {
        return tr("Looking for the post on the other server\u2026");
    }
    if (posting_) {
        return tr("Posting\u2026");
    }
    if (overLimit()) {
        return tr("%n character(s) over the limit.", nullptr, -remaining());
    }
    if (const QString problem = attachments_->problem(); !problem.isEmpty()) {
        return problem;
    }
    // 07 §3 — a post needs *something*: text, media or a poll. A photo with
    // no caption is a complete post and must not be refused for having no
    // words in it.
    const bool hasMedia =
        attachments_ != nullptr && attachments_->rowCount() > 0;
    if (body_.trimmed().isEmpty() && !hasMedia && !pollEnabled_ && quoting_.isEmpty()) {
        return tr("Write something, or attach a photo.");
    }
    if (attachments_ != nullptr && attachments_->busy()) {
        // A media_id the server has not finished with is a 422, so posting
        // waits rather than failing.
        return tr("Waiting for the upload to finish\u2026");
    }
    if (pollEnabled_) {
        const int filled = static_cast<int>(
            std::count_if(pollOptions_.cbegin(), pollOptions_.cend(),
                          [](const QString& o) { return !o.trimmed().isEmpty(); }));
        if (filled < 2) {
            return tr("A poll needs at least two answers.");
        }
    }
    if (const QString problem = scheduleProblem(); !problem.isEmpty()) {
        return problem;
    }
    // G49 — every part of a thread fits, and a thread is posted now.
    for (int i = 0; i < threadParts_.size(); ++i) {
        if (threadParts_.at(i).trimmed().isEmpty()) {
            continue;
        }
        const int over = models::ComposerText::characterCount(
                             sentText(i + 1), contentWarning_ ? spoiler_ : QString(), limits_)
                       - limits_.maxCharacters;
        if (over > 0) {
            return tr("Part %1 is %n character(s) over the limit.", nullptr, over).arg(i + 2);
        }
    }
    if (scheduledAt_.isValid() && std::any_of(threadParts_.cbegin(), threadParts_.cend(),
                                              [](const QString& p) { return !p.trimmed().isEmpty(); })) {
        return tr("A thread cannot be scheduled. Post it now, or schedule its parts one by one.");
    }
    if (scheduledAt_.isValid() && !postAs_.isEmpty()) {
        // The server forgets the team of a scheduled post, and would post it
        // in the person's own name.
        return tr("A post as a team can't be scheduled. Post it now.");
    }
    return {};
}

void ComposerController::reset()
{
    body_.clear();
    spoiler_.clear();
    contentWarning_ = false;
    sensitive_ = defaultSensitive_;
    visibility_ = defaultVisibility_;
    if (!defaultLanguage_.isEmpty()) {
        language_ = defaultLanguage_;
    }
    replyToId_.clear();
    replyToHandle_.clear();
    replyToExcerpt_.clear();
    replyFloor_.clear();
    replyToUrl_.clear();
    givenBody_.clear();
    givenSpoiler_.clear();
    opened_.reset();
    visibilityClamped_ = false;
    error_.clear();
    if (attachments_ != nullptr) {
        attachments_->clear();
    }
    renewKey();
    pollEnabled_ = false;
    pollMultiple_ = false;
    pollHideTotals_ = false;
    pollEndsAt_ = {};
    openedQuotePolicy_.clear();
    pollOptions_ = {QString(), QString()};
    scheduledAt_ = {};
    autosave_.stop();
    const bool wasEditing = !editingId_.isEmpty();
    editingId_.clear();
    draftId_.clear();
    threadParts_.clear();
    threadPosted_ = 0;
    quoting_.clear();
    quotePolicy_ = QStringLiteral("public");
    replyPolicy_.clear();
    aiGenerated_ = false;
    place_.clear();
    postAs_.clear();
    completions_.clear();
    completionToken_.clear();
    Q_EMIT bodyChanged();
    Q_EMIT spoilerChanged();
    Q_EMIT visibilityChanged();
    Q_EMIT sensitiveChanged();
    Q_EMIT replyChanged();
    Q_EMIT pollChanged();
    Q_EMIT scheduledChanged();
    Q_EMIT postingChanged();
    Q_EMIT threadChanged();
    Q_EMIT quoteChanged();
    Q_EMIT extrasChanged();
    Q_EMIT languageChanged();
    Q_EMIT completionsChanged();
    Q_EMIT draftsChanged();
    if (wasEditing) {
        Q_EMIT modeChanged();
    }
    tidyMedia();
    // An answer from another server is for a post that is gone.
    ++switchRequest_;
    switching_ = false;
    // The next post is the shown account's, whoever wrote the last one.
    if (author_.id != shown_.id) {
        adopt(shown_);
    }
}

void ComposerController::replyTo(const QString& statusId, const QString& handle,
                                 const QString& excerpt,
                                 const QString& parentVisibility)
{
    ReplyTarget target;
    target.statusId = statusId;
    target.handle = handle;
    target.excerpt = excerpt;
    target.visibility = parentVisibility;
    if (!handle.isEmpty()) {
        target.mentions = {handle};
    }
    reply(target);
}

bool ComposerController::reply(const ReplyTarget& target, const QString& text)
{
    if (target.statusId == replyToId_ && editingId_.isEmpty() && text.isEmpty() && !posting_
        && author_.id == shown_.id) {
        return true;   // already being answered: go on where it was left
    }
    if (!setAside()) {
        return false;
    }
    replyToId_ = target.statusId;
    replyToUrl_ = target.url;
    replyToHandle_ = target.handle;
    replyToExcerpt_ = target.excerpt;

    // Clamp to the parent's visibility, and remember that it was clamped so
    // the picker can say why.
    replyFloor_ = target.visibility;
    visibilityClamped_ = visibilityRank(replyFloor_) > visibilityRank(visibility_);
    if (visibilityClamped_) {
        visibility_ = replyFloor_;
    }
    givenBody_ = target.mentions.isEmpty() ? QString() : target.mentions.join(u' ') + u' ';
    body_ = text.isEmpty() ? givenBody_ : text;
    if (!target.spoiler.trimmed().isEmpty()) {
        contentWarning_ = true;
        spoiler_ = givenSpoiler_ = target.spoiler;
        sensitive_ = true;
    }
    if (target.sensitive) {
        sensitive_ = true;
    }
    renewKey();
    Q_EMIT visibilityChanged();
    Q_EMIT sensitiveChanged();
    Q_EMIT spoilerChanged();
    Q_EMIT replyChanged();
    Q_EMIT bodyChanged();
    return true;
}

bool ComposerController::compose(const QString& text, const QString& visibility)
{
    if (!setAside()) {
        return false;
    }
    body_ = givenBody_ = text;
    if (!visibility.isEmpty()) {
        visibility_ = visibility;
    }
    renewKey();
    Q_EMIT visibilityChanged();
    Q_EMIT bodyChanged();
    Q_EMIT openRequested();
    return true;
}

bool ComposerController::setAside()
{
    if (posting_) {
        Q_EMIT notice(tr("Your post is still being sent. Try again in a moment."));
        return false;
    }
    if (hasContent()) {
        if (!editingId_.isEmpty()) {
            // The published post stays as it is; the words are kept.
            const store::Draft words = toDraft();
            reset();
            body_ = words.body;
            spoiler_ = words.spoilerText;
            contentWarning_ = !spoiler_.isEmpty();
            saveDraft();
            Q_EMIT notice(tr("The post was not changed. Your new text is in your drafts."));
        } else {
            saveDraft();
            Q_EMIT notice(tr("What you were writing is in your drafts."));
        }
    }
    reset();
    return true;
}

void ComposerController::leave()
{
    if (posting_ || hasContent()) {
        return;
    }
    discard();
}

void ComposerController::setPosting(bool value, const QString& message)
{
    posting_ = value;
    error_ = message;
    Q_EMIT postingChanged();
    Q_EMIT bodyChanged();
}

QJsonObject ComposerController::pollPayload() const
{
    QJsonArray options;
    for (const QString& option : pollOptions_) {
        if (!option.trimmed().isEmpty()) {
            options.append(option.trimmed());
        }
    }
    int seconds = pollExpiresIn_;
    if (pollEndsAt_.isValid()) {
        // What is left of it, within what the server takes.
        seconds = static_cast<int>(std::clamp<qint64>(
            QDateTime::currentDateTimeUtc().secsTo(pollEndsAt_.toUTC()),
            limits_.minPollExpiration, limits_.maxPollExpiration));
    }
    QJsonObject poll{{QStringLiteral("options"), options},
                     {QStringLiteral("expires_in"), seconds},
                     {QStringLiteral("multiple"), pollMultiple_}};
    if (pollHideTotals_) {
        poll[u"hide_totals"] = true;
    }
    return poll;
}

QString ComposerController::sentText(int part) const
{
    const auto filled = static_cast<int>(
        std::count_if(threadParts_.cbegin(), threadParts_.cend(),
                      [](const QString& p) { return !p.trimmed().isEmpty(); }));
    return postText(part == 0 ? body_ : threadParts_.value(part - 1), threadPosted_ + part,
                    threadPosted_ + 1 + filled, numberThread_ && editingId_.isEmpty(),
                    aiGenerated_);
}

QJsonObject ComposerController::buildPayload() const { return postPayload(toDraft()); }

}  // namespace aloha::ui
