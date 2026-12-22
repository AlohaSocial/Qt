// SPDX-License-Identifier: GPL-3.0-or-later
// Batch 6 — the composer's flows beyond a single new post: editing and
// redrafting one's own post (G45), suggestions while typing (G46), drafts
// and the outbox (G47), scheduled posts (G48), threads (G49), the language
// list (G51) and pasting images (G52).
#include "aloha/ui/ComposerController.h"

#include "aloha/network/Endpoint.h"
#include "aloha/models/Json.h"
#include "aloha/store/DraftRepository.h"
#include "aloha/ui/PrivateMedia.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMimeData>

#include <algorithm>

namespace aloha::ui {

namespace {

QString newKey() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

}  // namespace

// -- Content and drafts ------------------------------------------------------

bool ComposerController::hasContent() const
{
    const bool parts = std::any_of(threadParts_.cbegin(), threadParts_.cend(),
                                   [](const QString& p) { return !p.trimmed().isEmpty(); });
    if (!editingId_.isEmpty()) {
        // In an edit, only what was changed is worth asking about.
        return !opened_ || *opened_ != editState();
    }
    const auto written = [](const QString& text, const QString& given) {
        return !text.trimmed().isEmpty() && text.trimmed() != given.trimmed();
    };
    return written(body_, givenBody_) || parts || pollEnabled_
        || (contentWarning_ && written(spoiler_, givenSpoiler_))
        || (attachments_ != nullptr && attachments_->rowCount() > 0);
}

QJsonObject ComposerController::editState() const
{
    return {{QStringLiteral("body"), body_},
            {QStringLiteral("spoiler"), contentWarning_ ? spoiler_ : QString()},
            {QStringLiteral("sensitive"), sensitive_},
            {QStringLiteral("language"), language_},
            {QStringLiteral("media"), attachments_->mediaAttributes()},
            {QStringLiteral("poll"), pollEnabled_ ? pollPayload() : QJsonObject()}};
}

void ComposerController::setDrafts(store::DraftRepository* store, const QString& accountId)
{
    if (draftStore_ != nullptr) {
        disconnect(draftStore_, nullptr, this, nullptr);
    }
    draftStore_ = store;
    draftAccount_ = accountId;
    if (draftStore_ != nullptr) {
        connect(draftStore_, &store::DraftRepository::changed, this,
                [this](const QString& account) {
                    if (account == draftAccount_) {
                        Q_EMIT draftsChanged();
                    }
                });
    }
    Q_EMIT draftsChanged();
}

void ComposerController::setDefaults(const QString& visibility, const QString& language,
                                     bool sensitive)
{
    defaultVisibility_ = visibility.isEmpty() ? QStringLiteral("public") : visibility;
    defaultLanguage_ = language;
    defaultSensitive_ = sensitive;
    // An untouched composer takes them at once.
    if (!hasContent() && editingId_.isEmpty() && replyToId_.isEmpty()) {
        visibility_ = defaultVisibility_;
        sensitive_ = defaultSensitive_;
        if (!defaultLanguage_.isEmpty()) {
            language_ = defaultLanguage_;
        }
        Q_EMIT visibilityChanged();
        Q_EMIT sensitiveChanged();
        Q_EMIT languageChanged();
    }
}

store::Draft ComposerController::toDraft() const
{
    store::Draft d;
    d.id = draftId_.isEmpty() ? newKey() : draftId_;
    d.accountId = draftOwner();
    d.body = body_;
    d.spoilerText = contentWarning_ ? spoiler_ : QString();
    d.visibility = visibility_;
    d.inReplyToId = replyToId_;
    d.mediaJson = QString::fromUtf8(
        QJsonDocument(attachments_ != nullptr ? attachments_->toJson() : QJsonArray())
            .toJson(QJsonDocument::Compact));
    if (pollEnabled_) {
        d.pollJson = QString::fromUtf8(
            QJsonDocument(pollPayload()).toJson(QJsonDocument::Compact));
    }
    d.scheduledAt = scheduledAt_;
    d.idempotencyKey = idempotencyKey_;
    d.extra = QJsonObject{
        {QStringLiteral("language"), language_},
        {QStringLiteral("sensitive"), sensitive_},
        {QStringLiteral("contentWarning"), contentWarning_},
        {QStringLiteral("threadParts"), QJsonArray::fromStringList(threadParts_)},
        {QStringLiteral("numberThread"), numberThread_},
        {QStringLiteral("replyToHandle"), replyToHandle_},
        {QStringLiteral("replyToExcerpt"), replyToExcerpt_},
        {QStringLiteral("replyToUrl"), replyToUrl_},
        {QStringLiteral("replyVisibility"), replyFloor_},
        {QStringLiteral("threadPosted"), threadPosted_},
        {QStringLiteral("quote"), QJsonObject::fromVariantMap(quoting_)},
        {QStringLiteral("quotePolicy"), quotePolicy_},
        {QStringLiteral("replyPolicy"), replyPolicy_},
        {QStringLiteral("aiGenerated"), aiGenerated_},
        {QStringLiteral("place"), QJsonObject::fromVariantMap(place_)},
        {QStringLiteral("postAs"), postAs_},
    };
    return d;
}

void ComposerController::fill(const store::Draft& d)
{
    reset();
    // A draft is written on by whoever wrote it.
    if (accounts_ != nullptr && d.accountId != author_.id) {
        if (const auto writer = accounts_->find(d.accountId)) {
            adopt(*writer);
        }
    }
    draftId_ = d.id;
    body_ = d.body;
    spoiler_ = d.spoilerText;
    contentWarning_ = d.extra.value(u"contentWarning").toBool() || !d.spoilerText.isEmpty();
    visibility_ = d.visibility.isEmpty() ? QStringLiteral("public") : d.visibility;
    replyToId_ = d.inReplyToId;
    replyToHandle_ = d.extra.value(u"replyToHandle").toString();
    replyToExcerpt_ = d.extra.value(u"replyToExcerpt").toString();
    replyToUrl_ = d.extra.value(u"replyToUrl").toString();
    replyFloor_ = d.extra.value(u"replyVisibility").toString();
    visibilityClamped_ = replying() && visibility_ == replyFloor_
                      && visibilityRank(replyFloor_) > 0;
    language_ = d.extra.value(u"language").toString(language_);
    sensitive_ = d.extra.value(u"sensitive").toBool();
    numberThread_ = d.extra.value(u"numberThread").toBool(true);
    threadParts_.clear();
    for (const QJsonValue& v : d.extra.value(u"threadParts").toArray()) {
        threadParts_.append(v.toString());
    }
    threadPosted_ = partsPosted(d);
    quoting_ = d.extra.value(u"quote").toObject().toVariantMap();
    quotePolicy_ = d.extra.value(u"quotePolicy").toString(QStringLiteral("public"));
    replyPolicy_ = d.extra.value(u"replyPolicy").toString();
    aiGenerated_ = d.extra.value(u"aiGenerated").toBool();
    place_ = d.extra.value(u"place").toObject().toVariantMap();
    postAs_ = d.extra.value(u"postAs").toString();
    if (attachments_ != nullptr) {
        attachments_->fromJson(QJsonDocument::fromJson(d.mediaJson.toUtf8()).array());
    }
    if (!d.pollJson.isEmpty()) {
        const QJsonObject poll = QJsonDocument::fromJson(d.pollJson.toUtf8()).object();
        pollEnabled_ = true;
        pollMultiple_ = poll.value(u"multiple").toBool();
        pollExpiresIn_ = poll.value(u"expires_in").toInt(pollExpiresIn_);
        pollOptions_.clear();
        for (const QJsonValue& v : poll.value(u"options").toArray()) {
            pollOptions_.append(v.toString());
        }
        while (pollOptions_.size() < 2) {
            pollOptions_.append(QString());
        }
    }
    scheduledAt_ = d.scheduledAt;
    if (!d.idempotencyKey.isEmpty()) {
        idempotencyKey_ = d.idempotencyKey;
    }
    Q_EMIT bodyChanged();
    Q_EMIT spoilerChanged();
    Q_EMIT visibilityChanged();
    Q_EMIT sensitiveChanged();
    Q_EMIT replyChanged();
    Q_EMIT pollChanged();
    Q_EMIT scheduledChanged();
    Q_EMIT languageChanged();
    Q_EMIT threadChanged();
    Q_EMIT quoteChanged();
    Q_EMIT extrasChanged();
    Q_EMIT draftsChanged();
}

void ComposerController::scheduleAutosave()
{
    // 2 s after the last change, as Android's DraftKeeper does. An edit of
    // a published post is not a draft: closing it keeps the post as it was.
    if (draftStore_ != nullptr && editingId_.isEmpty() && !posting_ && hasContent()) {
        autosave_.start();
    }
}

void ComposerController::saveDraft()
{
    autosave_.stop();
    if (draftStore_ == nullptr || draftOwner().isEmpty() || !editingId_.isEmpty()
        || !hasContent()) {
        return;
    }
    const store::Draft d = toDraft();
    if (draftStore_->save(d)) {
        draftId_ = d.id;
        Q_EMIT draftsChanged();
    }
}

void ComposerController::openDraft(const QString& id)
{
    if (draftStore_ == nullptr || refuseWhileSending(id)) {
        return;
    }
    if (id == draftId_ && !posting_) {
        Q_EMIT openRequested();   // it is the one being written
        return;
    }
    if (const std::optional<store::Draft> d = draftStore_->get(id)) {
        if (!setAside()) {
            return;
        }
        // A queued draft opened by hand is a draft again: the person is
        // writing it, and the outbox must not send it under their hands.
        store::Draft writable = *d;
        if (writable.queuedForSend) {
            writable.queuedForSend = false;
            draftStore_->save(writable);
        }
        fill(writable);
        Q_EMIT openRequested();
    }
}

bool ComposerController::refuseWhileSending(const QString& id)
{
    const bool sending = std::any_of(outboxRuns_.cbegin(), outboxRuns_.cend(),
                                     [&id](const OutboxRun& run) { return run.sending == id; });
    if (sending) {
        Q_EMIT notice(tr("That post is being sent right now."));
    }
    return sending;
}

void ComposerController::deleteDraft(const QString& id)
{
    if (refuseWhileSending(id)) {
        return;
    }
    if (draftStore_ != nullptr) {
        draftStore_->remove(id);
    }
    if (id == draftId_) {
        draftId_.clear();
    }
    tidyMedia();
    Q_EMIT draftsChanged();
}

void ComposerController::discard()
{
    autosave_.stop();
    if (!draftId_.isEmpty()) {
        deleteDraft(draftId_);
    }
    reset();
}

QVariantList ComposerController::drafts() const
{
    QVariantList out;
    if (draftStore_ == nullptr || draftAccount_.isEmpty()) {
        return out;
    }
    for (const store::Draft& d : draftStore_->drafts(draftAccount_)) {
        QString excerpt = d.body.simplified();
        if (excerpt.isEmpty()) {
            const int media = static_cast<int>(
                QJsonDocument::fromJson(d.mediaJson.toUtf8()).array().size());
            excerpt = media > 0 ? tr("%n attachment(s)", nullptr, media)
                    : !d.pollJson.isEmpty() ? tr("A poll") : tr("(empty)");
        }
        out.append(QVariantMap{
            {QStringLiteral("id"), d.id},
            {QStringLiteral("excerpt"), excerpt.left(140)},
            {QStringLiteral("spoiler"), d.spoilerText},
            {QStringLiteral("updated"), d.updatedAt.toLocalTime()},
            {QStringLiteral("updatedText"),
             QLocale().toString(d.updatedAt.toLocalTime(), QLocale::ShortFormat)},
            {QStringLiteral("queued"), d.queuedForSend},
            {QStringLiteral("replyTo"), d.extra.value(u"replyToHandle").toString()},
            {QStringLiteral("parts"), 1 + d.extra.value(u"threadParts").toArray().size()},
        });
    }
    return out;
}

int ComposerController::outboxCount() const
{
    return draftStore_ != nullptr && !draftAccount_.isEmpty()
        ? static_cast<int>(draftStore_->outbox(draftAccount_).size())
        : 0;
}

void ComposerController::sendOutbox()
{
    if (draftStore_ == nullptr) {
        return;
    }
    // Every account's, not only the shown one's: they wait side by side, and
    // none waits for another.
    const QStringList owners = accounts_ != nullptr ? draftStore_->outboxAccounts()
                                                    : QStringList{draftAccount_};
    for (const QString& id : owners) {
        if (!id.isEmpty() && !outboxRuns_.contains(id)) {
            outboxRuns_.insert(id, {});
            sendNextWaiting(id);
        }
    }
}

void ComposerController::sendNextWaiting(const QString& accountId)
{
    network::ApiClient* client = accounts_ == nullptr ? client_ : nullptr;
    if (accounts_ != nullptr) {
        if (const auto account = accounts_->find(accountId); account && account->signedIn) {
            client = account->client;
        }
    }
    OutboxRun& run = outboxRuns_[accountId];
    run.sending.clear();
    std::optional<store::Draft> next;
    for (const store::Draft& d : draftStore_->outbox(accountId)) {
        if (!run.tried.contains(d.id)) {
            next = d;
            break;
        }
    }
    const auto endRun = [this, accountId] {
        const int sent = outboxRuns_.take(accountId).sent;
        tidyMedia();
        if (sent > 0) {
            Q_EMIT outboxSent(sent, accountId);
        }
        Q_EMIT draftsChanged();
    };
    if (!next || client == nullptr) {
        endRun();
        return;
    }
    run.tried.insert(next->id);
    run.sending = next->id;
    auto* job = new PostJob(client, *next, this);
    run.job = job;
    connect(job, &PostJob::partSent, this, [this, job] { draftStore_->save(job->draft()); });
    connect(job, &PostJob::finished, this, [this, job, accountId, endRun](PostJob::Outcome outcome) {
        const store::Draft rest = job->draft();
        const auto keepAsDraft = [this, &rest] {
            store::Draft kept = rest;
            kept.queuedForSend = false;
            draftStore_->save(kept);
        };
        switch (outcome) {
        case PostJob::Outcome::Sent:
            draftStore_->remove(rest.id);
            ++outboxRuns_[accountId].sent;
            break;
        case PostJob::Outcome::Offline:
        case PostJob::Outcome::Later:
            // Everything stays queued for the next time.
            endRun();
            return;
        case PostJob::Outcome::Held:
            if (job->hasRest()) {
                keepAsDraft();
            } else {
                draftStore_->remove(rest.id);
            }
            Q_EMIT notice(job->reason());
            break;
        case PostJob::Outcome::Refused:
            // It becomes an ordinary draft the person can correct, and the
            // rest go on.
            keepAsDraft();
            Q_EMIT notice(tr("A post from the outbox was refused and is in your drafts: %1")
                              .arg(job->reason()));
            break;
        }
        sendNextWaiting(accountId);
    });
    job->start();
}

// -- Posting: new posts, threads, edits --------------------------------------

void ComposerController::post()
{
    if (!canPost() || client_ == nullptr) {
        return;
    }
    autosave_.stop();
    if (attachments_->saveDescriptions()) {
        // The descriptions first: once the post is up, the server takes no
        // more of them.
        setPosting(true);
        connect(attachments_, &AttachmentModel::descriptionsSettled, this, [this](bool ok) {
            if (!posting_) {
                return;
            }
            setPosting(false, ok ? QString() : attachments_->problem());
            if (ok) {
                post();
            }
        }, Qt::SingleShotConnection);
        return;
    }
    if (!editingId_.isEmpty()) {
        sendEdit();
        return;
    }
    sendPost();
}

void ComposerController::sendPost()
{
    // Kept as a draft first, so nothing written is lost whatever happens.
    const store::Draft d = toDraft();
    draftId_ = d.id;
    if (draftStore_ != nullptr && !d.accountId.isEmpty()) {
        draftStore_->save(d);
    }
    setPosting(true);
    const bool wasScheduled = scheduledAt_.isValid();
    const QDateTime when = scheduledAt_;
    auto* job = new PostJob(client_, d, this);
    job_ = job;
    connect(job, &PostJob::partSent, this, [this, job] {
        if (draftStore_ != nullptr && !job->draft().accountId.isEmpty()) {
            draftStore_->save(job->draft());
        }
    });
    connect(job, &PostJob::finished, this, [this, job, wasScheduled, when](PostJob::Outcome o) {
        settlePost(job, o, wasScheduled, when);
    });
    job->start();
}

void ComposerController::settlePost(PostJob* job, PostJob::Outcome outcome, bool wasScheduled,
                                    const QDateTime& when)
{
    const store::Draft rest = job->draft();
    const bool stored = draftStore_ != nullptr && !rest.accountId.isEmpty();
    const auto done = [this, &rest, stored] {
        if (stored) {
            draftStore_->remove(rest.id);
        }
        posting_ = false;
    };
    if (outcome == PostJob::Outcome::Sent) {
        done();
        if (wasScheduled) {
            Q_EMIT scheduledPostCreated(job->firstId(), when);
        } else {
            Q_EMIT posted(job->firstId());
        }
        reset();
        return;
    }
    if (outcome == PostJob::Outcome::Held && !job->hasRest()) {
        done();
        Q_EMIT held(job->reason());
        reset();
        return;
    }
    if (outcome == PostJob::Outcome::Offline && !wasScheduled && stored) {
        // G47 — no network: what was not sent waits in the outbox, with the
        // key it was sent with.
        store::Draft waiting = rest;
        waiting.queuedForSend = true;
        if (draftStore_->save(waiting)) {
            posting_ = false;
            reset();
            Q_EMIT queued();
            return;
        }
    }
    QString why = job->reason();
    if (job->sentParts() > 0 || outcome == PostJob::Outcome::Held) {
        // G49 — what was posted stays posted; the rest stays here, now
        // answering the last part that made it.
        posting_ = false;
        fill(rest);
        why = tr("Posted %1 of %2. The rest are still here: %3")
                  .arg(partsPosted(rest)).arg(job->totalParts()).arg(why);
        if (stored) {
            draftStore_->save(rest);
        }
    }
    setPosting(false, why);
}

void ComposerController::sendEdit()
{
    // G45 — PUT the post with what it says now. Media keep their ids;
    // their descriptions travel as media_attributes.
    QJsonObject payload = buildPayload();
    payload.remove(u"visibility");
    payload.remove(u"in_reply_to_id");
    payload.remove(u"scheduled_at");
    payload[u"spoiler_text"] = contentWarning_ ? spoiler_ : QString();
    payload[u"sensitive"] = sensitive_;
    if (attachments_ != nullptr) {
        payload[u"media_ids"] = QJsonArray::fromStringList(attachments_->readyMediaIds());
        payload[u"media_attributes"] = attachments_->mediaAttributes();
    }
    setPosting(true);
    const QString id = editingId_;
    client_->send(network::Endpoint::statuses::edit(id, payload))
        .then(this, [this, id](const network::Result<network::Response>& r) {
            if (!r) {
                setPosting(false, r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                    : r.error().serverMessage);
                return;
            }
            setPosting(false);
            Q_EMIT edited(id, r->object());
            reset();
        });
}

void ComposerController::beginEdit(const QString& statusId)
{
    if (shownClient() == nullptr || statusId.isEmpty()) {
        return;
    }
    shownClient()->send(network::Endpoint::statuses::fetch(statusId))
        .then(this, [this, statusId](const network::Result<network::Response>& status) {
            if (!status) {
                Q_EMIT notice(tr("Couldn't open the post for editing."));
                return;
            }
            const QJsonObject s = status->object();
            shownClient()->send(network::Endpoint::statuses::source(statusId))
                .then(this, [this, statusId, s](const network::Result<network::Response>& source) {
                    if (!source) {
                        Q_EMIT notice(tr("Couldn't open the post for editing."));
                        return;
                    }
                    const QJsonObject src = source->object();
                    if (!setAside()) {
                        return;
                    }
                    editingId_ = statusId;
                    body_ = src.value(u"text").toString();
                    spoiler_ = src.value(u"spoiler_text").toString();
                    contentWarning_ = !spoiler_.isEmpty();
                    visibility_ = s.value(u"visibility").toString(visibility_);
                    language_ = s.value(u"language").toString(language_);
                    sensitive_ = s.value(u"sensitive").toBool();
                    attachments_->addFromPost(s.value(u"media_attachments").toArray(), true);
                    const QJsonObject poll = s.value(u"poll").toObject();
                    if (!poll.isEmpty()) {
                        pollEnabled_ = true;
                        pollMultiple_ = poll.value(u"multiple").toBool();
                        pollOptions_.clear();
                        for (const QJsonValue& o : poll.value(u"options").toArray()) {
                            pollOptions_.append(o.toObject().value(u"title").toString());
                        }
                    }
                    opened_ = editState();
                    Q_EMIT bodyChanged();
                    Q_EMIT spoilerChanged();
                    Q_EMIT visibilityChanged();
                    Q_EMIT sensitiveChanged();
                    Q_EMIT languageChanged();
                    Q_EMIT pollChanged();
                    Q_EMIT modeChanged();
                    Q_EMIT openRequested();
                });
        });
}

void ComposerController::redraft(const QString& statusId)
{
    // Before the post is deleted, not after: there has to be room for it.
    if (shownClient() == nullptr || statusId.isEmpty() || !setAside()) {
        return;
    }
    // Delete first, as the web app does: the media are kept and only free
    // to go into a new post once the old one no longer holds them.
    shownClient()->send(network::Endpoint::statuses::redraft(statusId))
        .then(this, [this, statusId](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT notice(tr("Couldn't delete the post. It is still up."));
                return;
            }
            const QJsonObject s = r->object();
            reset();
            body_ = s.value(u"text").toString();
            spoiler_ = s.value(u"spoiler_text").toString();
            contentWarning_ = !spoiler_.isEmpty();
            visibility_ = s.value(u"visibility").toString(visibility_);
            language_ = s.value(u"language").toString(language_);
            sensitive_ = s.value(u"sensitive").toBool();
            replyToId_ = s.value(u"in_reply_to_id").toString();
            attachments_->addFromPost(s.value(u"media_attachments").toArray(), false);
            const QJsonObject poll = s.value(u"poll").toObject();
            if (!poll.isEmpty()) {
                pollEnabled_ = true;
                pollMultiple_ = poll.value(u"multiple").toBool();
                pollOptions_.clear();
                for (const QJsonValue& o : poll.value(u"options").toArray()) {
                    pollOptions_.append(o.toObject().value(u"title").toString());
                }
            }
            renewKey();
            Q_EMIT bodyChanged();
            Q_EMIT spoilerChanged();
            Q_EMIT visibilityChanged();
            Q_EMIT sensitiveChanged();
            Q_EMIT languageChanged();
            Q_EMIT replyChanged();
            Q_EMIT pollChanged();
            Q_EMIT redrafted(statusId);
            Q_EMIT openRequested();
            saveDraft();
        });
}

// -- Quotes --------------------------------------------------------------------

void ComposerController::quote(const QString& statusId, const QString& authorName,
                               const QString& excerpt)
{
    if (statusId.isEmpty()) {
        return;
    }
    if (!setAside()) {
        return;
    }
    quoting_ = QVariantMap{{QStringLiteral("statusId"), statusId},
                           {QStringLiteral("authorName"), authorName},
                           {QStringLiteral("excerpt"), excerpt.left(280)}};
    renewKey();
    Q_EMIT quoteChanged();
    Q_EMIT bodyChanged();
    Q_EMIT openRequested();
}

void ComposerController::clearQuote()
{
    quoting_.clear();
    renewKey();
    Q_EMIT quoteChanged();
    Q_EMIT bodyChanged();
}

// The choices beside the text: part of the post, so part of its draft.

void ComposerController::extraTouched()
{
    renewKey();
    Q_EMIT extrasChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::setReplyPolicy(const QString& value)
{
    if (replyPolicy_ != value) {
        replyPolicy_ = value;
        extraTouched();
    }
}

void ComposerController::setAiGenerated(bool value)
{
    if (aiGenerated_ != value) {
        aiGenerated_ = value;
        extraTouched();
    }
}

void ComposerController::setPlace(const QVariantMap& value)
{
    if (place_ != value) {
        place_ = value;
        extraTouched();
    }
}

void ComposerController::setPostAs(const QString& value)
{
    if (postAs_ != value) {
        postAs_ = value;
        extraTouched();
    }
}

void ComposerController::setQuotePolicy(const QString& policy)
{
    static const QStringList allowed{QStringLiteral("public"), QStringLiteral("followers"),
                                     QStringLiteral("nobody")};
    if (allowed.contains(policy) && quotePolicy_ != policy) {
        quotePolicy_ = policy;
        renewKey();
        Q_EMIT quoteChanged();
        scheduleAutosave();
    }
}

void ComposerController::attachGif(const QString& slug, const QString& title)
{
    if (client_ == nullptr || slug.isEmpty() || attachments_ == nullptr) {
        return;
    }
    network::Endpoint e;
    e.method = network::Endpoint::Method::Post;
    e.path = QStringLiteral("api/v1/media/from-gif");
    e.withJsonBody(QJsonObject{{QStringLiteral("slug"), slug}});
    const QString owner = draftOwner();
    client_->send(e).then(this, [this, title, owner](const network::Result<network::Response>& r) {
        if (!r) {
            Q_EMIT notice(tr("Couldn't add the GIF"));
            return;
        }
        if (posting_ || draftOwner() != owner) {
            return;
        }
        const QJsonObject m = r->object();
        const int row = attachments_->rowCount();
        attachments_->addExisting(models::readId(m.value(u"id")),
                                  QUrl(m.value(u"preview_url").toString(m.value(u"url").toString())),
                                  m.value(u"description").toString(), true, false);
        if (m.value(u"description").toString().isEmpty()) {
            attachments_->setDescription(row, title);
        }
    });
}

// -- Threads -------------------------------------------------------------------

void ComposerController::setNumberThread(bool on)
{
    if (numberThread_ != on) {
        numberThread_ = on;
        renewKey();
        Q_EMIT threadChanged();
        Q_EMIT bodyChanged();
        scheduleAutosave();
    }
}

void ComposerController::addThreadPart()
{
    threadParts_.append(QString());
    Q_EMIT threadChanged();
}

void ComposerController::removeThreadPart(int index)
{
    if (index >= 0 && index < threadParts_.size()) {
        threadParts_.removeAt(index);
        renewKey();
        Q_EMIT threadChanged();
        Q_EMIT bodyChanged();
        scheduleAutosave();
    }
}

void ComposerController::setThreadPart(int index, const QString& text)
{
    if (index >= 0 && index < threadParts_.size() && threadParts_.at(index) != text) {
        threadParts_[index] = text;
        renewKey();
        Q_EMIT bodyChanged();
        scheduleAutosave();
    }
}

// -- Suggestions ----------------------------------------------------------------

void ComposerController::clearCompletions()
{
    ++completionGeneration_;
    pendingEmojiToken_.clear();
    if (!completions_.isEmpty() || !completionToken_.isEmpty()) {
        completions_.clear();
        completionToken_.clear();
        Q_EMIT completionsChanged();
    }
}

void ComposerController::complete(const QString& token)
{
    const QString query = token.mid(1);
    const QChar sigil = token.isEmpty() ? QChar() : token.at(0);
    const bool wanted = (sigil == u'@' && query.size() >= 1) || (sigil == u'#' && query.size() >= 1)
                     || (sigil == u':' && query.size() >= 2);
    if (!wanted) {
        clearCompletions();
        return;
    }
    const int generation = ++completionGeneration_;
    const auto publish = [this, token, generation](const QVariantList& list) {
        if (generation != completionGeneration_) {
            return;   // an older word's answer, after a newer word was typed
        }
        completions_ = list;
        completionToken_ = list.isEmpty() ? QString() : token;
        Q_EMIT completionsChanged();
    };

    if (sigil == u':') {
        if (customEmojis_.isEmpty()) {
            pendingEmojiToken_ = token;
            loadCustomEmojis();
        }
        QVariantList list;
        for (const QVariant& e : std::as_const(customEmojis_)) {
            const QVariantMap emoji = e.toMap();
            const QString code = emoji.value(QStringLiteral("shortcode")).toString();
            if (code.contains(query, Qt::CaseInsensitive)) {
                list.append(QVariantMap{
                    {QStringLiteral("kind"), QStringLiteral("emoji")},
                    {QStringLiteral("insert"), u':' + code + u':'},
                    {QStringLiteral("label"), u':' + code + u':'},
                    {QStringLiteral("detail"), QString()},
                    {QStringLiteral("image"), emoji.value(QStringLiteral("url"))}});
                if (list.size() >= 8) {
                    break;
                }
            }
        }
        publish(list);
        return;
    }
    if (client_ == nullptr) {
        return;
    }
    if (sigil == u'@') {
        client_->send(network::Endpoint::accounts::search(query, 6))
            .then(this, [publish](const network::Result<network::Response>& r) {
                QVariantList list;
                if (r) {
                    for (const QJsonValue& v : r->array()) {
                        const QJsonObject a = v.toObject();
                        const QString acct = a.value(u"acct").toString();
                        const QString name = a.value(u"display_name").toString();
                        list.append(QVariantMap{
                            {QStringLiteral("kind"), QStringLiteral("account")},
                            {QStringLiteral("insert"), u'@' + acct},
                            {QStringLiteral("label"), name.isEmpty() ? a.value(u"username").toString() : name},
                            {QStringLiteral("detail"), u'@' + acct},
                            {QStringLiteral("image"), a.value(u"avatar_static").toString()}});
                    }
                }
                publish(list);
            });
        return;
    }
    client_->send(network::Endpoint::misc::search(query, QStringLiteral("hashtags"), false, 6))
        .then(this, [publish](const network::Result<network::Response>& r) {
            QVariantList list;
            if (r) {
                for (const QJsonValue& v : r->object().value(u"hashtags").toArray()) {
                    const QString name = v.toObject().value(u"name").toString();
                    list.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("hashtag")},
                                            {QStringLiteral("insert"), u'#' + name},
                                            {QStringLiteral("label"), u'#' + name},
                                            {QStringLiteral("detail"), QString()},
                                            {QStringLiteral("image"), QString()}});
                }
            }
            publish(list);
        });
}

int ComposerController::applyCompletion(const QString& token, const QString& replacement,
                                        int cursor)
{
    qsizetype start = cursor - token.size();
    if (start < 0 || body_.mid(start, token.size()) != token) {
        start = body_.lastIndexOf(token, std::max(0, cursor - 1));
    }
    if (start < 0) {
        return cursor;
    }
    const QString next = body_.left(start) + replacement + u' ' + body_.mid(start + token.size());
    setBody(next);
    clearCompletions();
    return static_cast<int>(start + replacement.size() + 1);
}

void ComposerController::loadCustomEmojis()
{
    if (client_ == nullptr || customEmojisLoaded_) {
        return;
    }
    customEmojisLoaded_ = true;
    client_->send(network::Endpoint::instance::customEmojis())
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                customEmojisLoaded_ = false;
                return;
            }
            QVariantList list;
            for (const QJsonValue& v : r->array()) {
                const QJsonObject e = v.toObject();
                if (e.contains(u"visible_in_picker") && !e.value(u"visible_in_picker").toBool()) {
                    continue;
                }
                list.append(QVariantMap{
                    {QStringLiteral("shortcode"), e.value(u"shortcode").toString()},
                    {QStringLiteral("url"), e.value(u"static_url").toString(e.value(u"url").toString())},
                    {QStringLiteral("category"), e.value(u"category").toString()}});
            }
            customEmojis_ = list;
            Q_EMIT customEmojisChanged();
            if (!pendingEmojiToken_.isEmpty()) {
                const QString token = std::exchange(pendingEmojiToken_, QString());
                complete(token);
            }
        });
}

// -- Languages -------------------------------------------------------------------

QVariantList ComposerController::languages()
{
    // Every language with an ISO 639-1 code, named in English and in itself,
    // ordered by the English name — the list a person scans for their own.
    struct Entry {
        QString code;
        QString name;
        QString native;
    };
    QList<Entry> entries;
    QSet<QString> seen;
    for (int value = QLocale::Abkhazian; value <= QLocale::LastLanguage; ++value) {
        const auto language = static_cast<QLocale::Language>(value);
        const QString code = QLocale::languageToCode(language, QLocale::ISO639Part1);
        if (code.size() != 2 || seen.contains(code)) {
            continue;
        }
        seen.insert(code);
        entries.append({code, QLocale::languageToString(language),
                        QLocale(language).nativeLanguageName()});
    }
    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.name.localeAwareCompare(b.name) < 0; });
    QVariantList out;
    for (const Entry& e : entries) {
        // "American English" says no more than "English" does.
        const bool sameName = e.native.isEmpty() || e.native.contains(e.name, Qt::CaseInsensitive)
                           || e.name.contains(e.native, Qt::CaseInsensitive);
        out.append(QVariantMap{
            {QStringLiteral("code"), e.code},
            {QStringLiteral("name"), sameName ? e.name : QStringLiteral("%1 — %2").arg(e.name, e.native)}});
    }
    return out;
}

// -- Scheduled posts ---------------------------------------------------------------

void ComposerController::refreshScheduled()
{
    if (shownClient() == nullptr) {
        return;
    }
    scheduledLoading_ = true;
    Q_EMIT scheduledPostsChanged();
    shownClient()->send(network::Endpoint::scheduled::all())
        .then(this, [this](const network::Result<network::Response>& r) {
            scheduledLoading_ = false;
            QVariantList list;
            if (r) {
                for (const QJsonValue& v : r->array()) {
                    const QJsonObject s = v.toObject();
                    const QJsonObject params = s.value(u"params").toObject();
                    list.append(QVariantMap{
                        {QStringLiteral("id"), s.value(u"id").toString()},
                        {QStringLiteral("when"),
                         QDateTime::fromString(s.value(u"scheduled_at").toString(), Qt::ISODate)
                             .toLocalTime()},
                        {QStringLiteral("whenText"),
                         QLocale().toString(QDateTime::fromString(s.value(u"scheduled_at").toString(),
                                                                  Qt::ISODate).toLocalTime(),
                                            QLocale::ShortFormat)},
                        {QStringLiteral("text"), params.value(u"text").toString()},
                        {QStringLiteral("mediaCount"),
                         static_cast<int>(s.value(u"media_attachments").toArray().size())},
                        {QStringLiteral("params"), params.toVariantMap()},
                        {QStringLiteral("mediaIds"), [&s] {
                             QStringList ids;
                             for (const QJsonValue& m : s.value(u"media_attachments").toArray()) {
                                 ids.append(m.toObject().value(u"id").toString());
                             }
                             return ids;
                         }()}});
                }
                std::sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
                    return a.toMap().value(QStringLiteral("when")).toDateTime()
                         < b.toMap().value(QStringLiteral("when")).toDateTime();
                });
            }
            scheduled_ = list;
            Q_EMIT scheduledPostsChanged();
        });
}

void ComposerController::rescheduleScheduled(const QString& id, const QDateTime& when)
{
    if (shownClient() == nullptr) {
        return;
    }
    if (when.toUTC() < QDateTime::currentDateTimeUtc().addSecs(kMinScheduleSeconds)) {
        Q_EMIT notice(tr("Choose a time at least five minutes from now."));
        return;
    }
    shownClient()->send(network::Endpoint::scheduled::reschedule(id, when))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT notice(r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                : r.error().serverMessage);
            }
            refreshScheduled();
        });
}

void ComposerController::cancelScheduled(const QString& id)
{
    if (shownClient() == nullptr) {
        return;
    }
    shownClient()->send(network::Endpoint::scheduled::cancel(id))
        .then(this, [this](const network::Result<network::Response>&) { refreshScheduled(); });
}

void ComposerController::postScheduledNow(const QString& id)
{
    if (shownClient() == nullptr) {
        return;
    }
    QVariantMap item;
    for (const QVariant& v : std::as_const(scheduled_)) {
        if (v.toMap().value(QStringLiteral("id")).toString() == id) {
            item = v.toMap();
        }
    }
    if (item.isEmpty()) {
        return;
    }
    // The scheduled one goes first, so the post cannot exist twice.
    shownClient()->send(network::Endpoint::scheduled::cancel(id))
        .then(this, [this, item](const network::Result<network::Response>& cancelled) {
            if (!cancelled) {
                Q_EMIT notice(tr("Couldn't post it now. It is still scheduled."));
                return;
            }
            QJsonObject payload;
            const QVariantMap params = item.value(QStringLiteral("params")).toMap();
            payload[u"status"] = params.value(QStringLiteral("text")).toString();
            for (const char* key : {"spoiler_text", "visibility", "language", "in_reply_to_id"}) {
                const QString value = params.value(QString::fromLatin1(key)).toString();
                if (!value.isEmpty()) {
                    payload[QString::fromLatin1(key)] = value;
                }
            }
            if (params.value(QStringLiteral("sensitive")).toBool()) {
                payload[u"sensitive"] = true;
            }
            const QStringList media = item.value(QStringLiteral("mediaIds")).toStringList();
            if (!media.isEmpty()) {
                payload[u"media_ids"] = QJsonArray::fromStringList(media);
            }
            shownClient()->send(network::Endpoint::statuses::create(payload, newKey()))
                .then(this, [this](const network::Result<network::Response>& r) {
                    if (!r) {
                        Q_EMIT notice(tr("Couldn't post it: %1").arg(
                            r.error().serverMessage.isEmpty() ? r.error().toString()
                                                              : r.error().serverMessage));
                    } else {
                        Q_EMIT posted(r->object().value(u"id").toString());
                    }
                    refreshScheduled();
                });
        });
}

void ComposerController::tidyMedia() const
{
    if (draftStore_ == nullptr) {
        return;
    }
    QSet<QString> keep = AttachmentModel::filesInUse();
    for (const QString& json : draftStore_->mediaOfAll()) {
        for (const QJsonValue& v : QJsonDocument::fromJson(json.toUtf8()).array()) {
            if (const QString file = v.toObject().value(u"file").toString(); !file.isEmpty()) {
                keep.insert(file);
            }
        }
    }
    privatemedia::sweep(keep);
}

// -- Clipboard and text cards -----------------------------------------------------

QUrl ComposerController::temporaryImageUrl() const
{
    return QUrl::fromLocalFile(privatemedia::newFile(QStringLiteral("png")));
}

bool ComposerController::pasteFromClipboard()
{
    auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    if (app == nullptr || attachments_ == nullptr) {
        return false;
    }
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    if (mime == nullptr) {
        return false;
    }
    // Files first: a copied photo file pastes as itself, not as a re-encoded
    // screenshot of its icon.
    static const QStringList mediaSuffixes{
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"),
        QStringLiteral("webp"), QStringLiteral("heic"), QStringLiteral("avif"), QStringLiteral("mp4"),
        QStringLiteral("mov"), QStringLiteral("webm"), QStringLiteral("m4v")};
    bool attached = false;
    if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            if (url.isLocalFile()
                && mediaSuffixes.contains(QFileInfo(url.toLocalFile()).suffix().toLower())) {
                attachments_->attach(url);
                attached = true;
            }
        }
    }
    if (!attached && mime->hasImage()) {
        const QImage image = qvariant_cast<QImage>(mime->imageData());
        if (!image.isNull()) {
            const QUrl target = temporaryImageUrl();
            if (image.save(target.toLocalFile(), "PNG")) {
                attachments_->attach(target);
                attached = true;
            }
        }
    }
    return attached;
}

}  // namespace aloha::ui
