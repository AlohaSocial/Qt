// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ComposerController.h"

#include "aloha/html/Parser.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>

namespace aloha::ui {

ComposerController::ComposerController(network::ApiClient* client, QObject* parent)
    : QObject(parent), client_(client),
      attachments_(new AttachmentModel(nullptr, this)),
      idempotencyKey_(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    // 07 §5 — the key covers the whole post, so anything that changes what
    // would be sent regenerates it. Attaching a photo makes a different post.
    connect(attachments_, &AttachmentModel::countChanged, this, [this] {
        idempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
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

void ComposerController::setBody(const QString& value)
{
    if (body_ == value) {
        return;
    }
    body_ = value;
    // The key is regenerated only when content changes, so a retry of the
    // same post reuses it and cannot double-post.
    idempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Q_EMIT bodyChanged();
}

void ComposerController::setSpoilerText(const QString& value)
{
    if (spoiler_ == value) {
        return;
    }
    spoiler_ = value;
    Q_EMIT spoilerChanged();
    Q_EMIT bodyChanged();   // the spoiler counts against the same budget
}

void ComposerController::setContentWarning(bool value)
{
    if (contentWarning_ == value) {
        return;
    }
    contentWarning_ = value;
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
    if (replying() && visibilityClamped_
        && visibilityRank(wanted) < visibilityRank(visibility_)) {
        wanted = visibility_;
    }
    if (visibility_ == wanted) {
        return;
    }
    visibility_ = wanted;
    Q_EMIT visibilityChanged();
}

void ComposerController::setSensitive(bool value)
{
    if (sensitive_ == value) {
        return;
    }
    sensitive_ = value;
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
    if (pollEnabled_ && attachments_ != nullptr) {
        // Opening a poll discards nothing silently: the tray is emptied and
        // the uploads cancelled, because the two cannot travel together.
        attachments_->clear();
    }
    if (!pollEnabled_) {
        pollOptions_ = {QString(), QString()};
        pollMultiple_ = false;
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
    Q_EMIT pollChanged();
}

void ComposerController::setPollExpiresIn(int seconds)
{
    const int clamped =
        std::clamp(seconds, limits_.minPollExpiration, limits_.maxPollExpiration);
    if (pollExpiresIn_ == clamped) {
        return;
    }
    pollExpiresIn_ = clamped;
    Q_EMIT pollChanged();
}

void ComposerController::addPollOption()
{
    if (pollOptions_.size() >= limits_.maxPollOptions) {
        return;
    }
    pollOptions_.append(QString());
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
    Q_EMIT languageChanged();
}

void ComposerController::setScheduledAt(const QDateTime& when)
{
    if (scheduledAt_ == when) {
        return;
    }
    scheduledAt_ = when;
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
        body_, contentWarning_ ? spoiler_ : QString(), limits_);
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
    if (posting_) {
        return tr("Posting\u2026");
    }
    if (overLimit()) {
        return tr("%n character(s) over the limit.", nullptr, -remaining());
    }
    // 07 §3 — a post needs *something*: text, media or a poll. A photo with
    // no caption is a complete post and must not be refused for having no
    // words in it.
    const bool hasMedia =
        attachments_ != nullptr && !attachments_->readyMediaIds().isEmpty();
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
        const int over = models::ComposerText::characterCount(threadParts_.at(i), {}, limits_)
                       - limits_.maxCharacters;
        if (over > 0) {
            return tr("Part %1 is %n character(s) over the limit.", nullptr, over).arg(i + 2);
        }
    }
    if (scheduledAt_.isValid() && std::any_of(threadParts_.cbegin(), threadParts_.cend(),
                                              [](const QString& p) { return !p.trimmed().isEmpty(); })) {
        return tr("A thread cannot be scheduled. Post it now, or schedule its parts one by one.");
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
    visibilityClamped_ = false;
    error_.clear();
    idempotencyKey_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (attachments_ != nullptr) {
        attachments_->clear();
    }
    pollEnabled_ = false;
    pollMultiple_ = false;
    pollOptions_ = {QString(), QString()};
    scheduledAt_ = {};
    autosave_.stop();
    const bool wasEditing = !editingId_.isEmpty();
    editingId_.clear();
    draftId_.clear();
    threadParts_.clear();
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
    Q_EMIT completionsChanged();
    Q_EMIT draftsChanged();
    if (wasEditing) {
        Q_EMIT modeChanged();
    }
}

void ComposerController::replyTo(const QString& statusId, const QString& handle,
                                 const QString& excerpt,
                                 const QString& parentVisibility)
{
    replyToId_     = statusId;
    replyToHandle_ = handle;
    replyToExcerpt_ = excerpt;

    // Clamp to the parent's visibility, and remember that it was clamped so
    // the picker can say why.
    visibilityClamped_ = visibilityRank(parentVisibility) > visibilityRank(visibility_);
    if (visibilityClamped_) {
        visibility_ = parentVisibility;
        Q_EMIT visibilityChanged();
    }
    if (!handle.isEmpty() && !body_.contains(handle)) {
        body_ = handle + u' ' + body_;
        Q_EMIT bodyChanged();
    }
    Q_EMIT replyChanged();
}

void ComposerController::setPosting(bool value, const QString& message)
{
    posting_ = value;
    error_ = message;
    Q_EMIT postingChanged();
    Q_EMIT bodyChanged();
}

QJsonObject ComposerController::buildPayload() const
{
    // 07 §2 — the games are played here, once, at the moment of posting, so
    // what travels is plain text and nothing can be re-rolled afterwards.
    QJsonObject payload;
    payload[u"status"] = models::ComposerText::playGames(body_);
    payload[u"visibility"] = visibility_;
    if (contentWarning_ && !spoiler_.trimmed().isEmpty()) {
        payload[u"spoiler_text"] = spoiler_;
    }
    if (sensitive_) {
        payload[u"sensitive"] = true;
    }
    if (!replyToId_.isEmpty()) {
        payload[u"in_reply_to_id"] = replyToId_;
    }
    if (!language_.isEmpty()) {
        payload[u"language"] = language_;
    }

    if (attachments_ != nullptr) {
        const QStringList ids = attachments_->readyMediaIds();
        if (!ids.isEmpty()) {
            QJsonArray mediaIds;
            for (const QString& id : ids) {
                mediaIds.append(id);
            }
            payload[u"media_ids"] = mediaIds;
        }
    }

    if (pollEnabled_) {
        QJsonArray options;
        for (const QString& option : pollOptions_) {
            if (!option.trimmed().isEmpty()) {
                options.append(option.trimmed());
            }
        }
        payload[u"poll"] = QJsonObject{
            {QStringLiteral("options"), options},
            {QStringLiteral("expires_in"), pollExpiresIn_},
            {QStringLiteral("multiple"), pollMultiple_},
        };
    }

    // G35 — the post quoted, and who may quote this one.
    if (const QString quoted = quoting_.value(QStringLiteral("statusId")).toString(); !quoted.isEmpty()) {
        payload[u"quoted_status_id"] = quoted;
    }
    if (quotePolicy_ != QLatin1String("public")) {
        payload[u"quote_approval_policy"] = quotePolicy_;
    }
    // G56 — Nextcloud Social's own fields, sent only when chosen.
    if (!replyPolicy_.isEmpty()) {
        payload[u"reply_policy"] = replyPolicy_;
    }
    if (aiGenerated_) {
        payload[u"ai_generated"] = true;
    }
    if (const int placeId = place_.value(QStringLiteral("id")).toInt(); placeId > 0) {
        payload[u"place_id"] = placeId;
    }
    if (!postAs_.isEmpty()) {
        payload[u"post_as"] = postAs_;
    }

    if (scheduledAt_.isValid()) {
        // The server wants ISO 8601 in UTC; a local-time string is accepted
        // by Mastodon and silently reinterpreted, which is how a post ends
        // up an hour out.
        payload[u"scheduled_at"] = scheduledAt_.toUTC().toString(Qt::ISODate);
    }
    return payload;
}

}  // namespace aloha::ui
