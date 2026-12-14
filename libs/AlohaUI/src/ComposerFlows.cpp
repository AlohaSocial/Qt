// SPDX-License-Identifier: GPL-3.0-or-later
// Batch 6 — the composer's flows beyond a single new post: editing and
// redrafting one's own post (G45), suggestions while typing (G46), drafts
// and the outbox (G47), scheduled posts (G48), threads (G49), the language
// list (G51) and pasting images (G52).
#include "aloha/ui/ComposerController.h"

#include "aloha/network/Endpoint.h"
#include "aloha/store/DraftRepository.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMimeData>
#include <QStandardPaths>

#include <algorithm>

namespace aloha::ui {

namespace {

QString newKey() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

bool isVideoType(const QString& type)
{
    return type == QLatin1String("video") || type == QLatin1String("gifv");
}

/// The payload a queued draft is sent with: what the composer would have
/// built from it.
QJsonObject payloadFor(const store::Draft& d)
{
    QJsonObject payload;
    payload[u"status"] = models::ComposerText::playGames(d.body);
    payload[u"visibility"] = d.visibility;
    if (!d.spoilerText.trimmed().isEmpty()) {
        payload[u"spoiler_text"] = d.spoilerText;
    }
    if (d.extra.value(u"sensitive").toBool()) {
        payload[u"sensitive"] = true;
    }
    if (!d.inReplyToId.isEmpty()) {
        payload[u"in_reply_to_id"] = d.inReplyToId;
    }
    if (const QString language = d.extra.value(u"language").toString(); !language.isEmpty()) {
        payload[u"language"] = language;
    }
    QJsonArray ids;
    for (const QJsonValue& m : QJsonDocument::fromJson(d.mediaJson.toUtf8()).array()) {
        ids.append(m.toObject().value(u"id").toString());
    }
    if (!ids.isEmpty()) {
        payload[u"media_ids"] = ids;
    }
    if (!d.pollJson.isEmpty()) {
        payload[u"poll"] = QJsonDocument::fromJson(d.pollJson.toUtf8()).object();
    }
    return payload;
}

}  // namespace

// -- Content and drafts ------------------------------------------------------

bool ComposerController::hasContent() const
{
    const bool parts = std::any_of(threadParts_.cbegin(), threadParts_.cend(),
                                   [](const QString& p) { return !p.trimmed().isEmpty(); });
    return !body_.trimmed().isEmpty() || parts || pollEnabled_
        || (contentWarning_ && !spoiler_.trimmed().isEmpty())
        || (attachments_ != nullptr && attachments_->rowCount() > 0);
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
    d.accountId = draftAccount_;
    d.body = body_;
    d.spoilerText = contentWarning_ ? spoiler_ : QString();
    d.visibility = visibility_;
    d.inReplyToId = replyToId_;
    d.mediaJson = QString::fromUtf8(
        QJsonDocument(attachments_ != nullptr ? attachments_->toJson() : QJsonArray())
            .toJson(QJsonDocument::Compact));
    if (pollEnabled_) {
        d.pollJson = QString::fromUtf8(
            QJsonDocument(buildPayload().value(u"poll").toObject()).toJson(QJsonDocument::Compact));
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
    };
    return d;
}

void ComposerController::fill(const store::Draft& d)
{
    reset();
    draftId_ = d.id;
    body_ = d.body;
    spoiler_ = d.spoilerText;
    contentWarning_ = d.extra.value(u"contentWarning").toBool() || !d.spoilerText.isEmpty();
    visibility_ = d.visibility.isEmpty() ? QStringLiteral("public") : d.visibility;
    replyToId_ = d.inReplyToId;
    replyToHandle_ = d.extra.value(u"replyToHandle").toString();
    replyToExcerpt_ = d.extra.value(u"replyToExcerpt").toString();
    language_ = d.extra.value(u"language").toString(language_);
    sensitive_ = d.extra.value(u"sensitive").toBool();
    numberThread_ = d.extra.value(u"numberThread").toBool(true);
    threadParts_.clear();
    for (const QJsonValue& v : d.extra.value(u"threadParts").toArray()) {
        threadParts_.append(v.toString());
    }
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
    if (draftStore_ == nullptr || draftAccount_.isEmpty() || !editingId_.isEmpty()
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
    if (draftStore_ == nullptr) {
        return;
    }
    if (const std::optional<store::Draft> d = draftStore_->get(id)) {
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

void ComposerController::deleteDraft(const QString& id)
{
    if (draftStore_ != nullptr) {
        draftStore_->remove(id);
    }
    if (id == draftId_) {
        draftId_.clear();
    }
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

bool ComposerController::isOffline(int kind)
{
    return kind == static_cast<int>(network::ApiError::Kind::Transport);
}

void ComposerController::queueCurrent()
{
    if (draftStore_ == nullptr || draftAccount_.isEmpty()) {
        return;
    }
    store::Draft d = toDraft();
    d.queuedForSend = true;
    draftStore_->save(d);
    draftId_.clear();
    reset();
    Q_EMIT queued();
    Q_EMIT draftsChanged();
}

void ComposerController::sendOutbox()
{
    if (sendingOutbox_ || client_ == nullptr || draftStore_ == nullptr || draftAccount_.isEmpty()) {
        return;
    }
    const QList<store::Draft> waiting = draftStore_->outbox(draftAccount_);
    if (waiting.isEmpty()) {
        return;
    }
    sendingOutbox_ = true;
    auto sent = std::make_shared<int>(0);
    auto next = std::make_shared<std::function<void(int)>>();
    *next = [this, waiting, sent, next](int index) {
        if (index >= waiting.size() || client_ == nullptr) {
            sendingOutbox_ = false;
            if (*sent > 0) {
                Q_EMIT outboxSent(*sent);
                Q_EMIT posted(QString());
            }
            Q_EMIT draftsChanged();
            return;
        }
        const store::Draft d = waiting.at(index);
        client_->send(network::Endpoint::statuses::create(payloadFor(d), d.idempotencyKey))
            .then(this, [this, d, index, sent, next](const network::Result<network::Response>& r) {
                if (!r && r.error().kind == network::ApiError::Kind::Transport) {
                    // Still offline: everything stays queued for next time.
                    sendingOutbox_ = false;
                    Q_EMIT draftsChanged();
                    return;
                }
                if (!r) {
                    // Refused: it becomes an ordinary draft the person can
                    // correct, and the rest go on.
                    store::Draft kept = d;
                    kept.queuedForSend = false;
                    draftStore_->save(kept);
                    Q_EMIT notice(tr("A post from the outbox was refused and is in your drafts: %1")
                                      .arg(r.error().serverMessage.isEmpty()
                                               ? r.error().toString() : r.error().serverMessage));
                } else {
                    draftStore_->remove(d.id);
                    ++*sent;
                }
                (*next)(index + 1);
            });
    };
    (*next)(0);
}

// -- Posting: new posts, threads, edits --------------------------------------

void ComposerController::post()
{
    if (!canPost() || client_ == nullptr) {
        return;
    }
    autosave_.stop();

    if (!editingId_.isEmpty()) {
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
                    setPosting(false, r.error().serverMessage.isEmpty()
                                          ? r.error().toString() : r.error().serverMessage);
                    return;
                }
                setPosting(false);
                Q_EMIT edited(id, r->object());
                reset();
            });
        return;
    }

    // Kept as a draft first, so nothing written is lost whatever happens.
    saveDraft();
    QStringList parts{body_};
    for (const QString& part : std::as_const(threadParts_)) {
        if (!part.trimmed().isEmpty()) {
            parts.append(part);
        }
    }
    setPosting(true);
    postPart(0, replyToId_, parts, buildPayload(), QString());
}

void ComposerController::postPart(int index, const QString& inReplyTo, const QStringList& parts,
                                  const QJsonObject& base, const QString& firstId)
{
    QJsonObject payload = base;
    QString text = parts.at(index);
    if (numberThread_ && parts.size() > 1) {
        text += QStringLiteral("\n\n%1/%2").arg(index + 1).arg(parts.size());
    }
    payload[u"status"] = models::ComposerText::playGames(text);
    if (index > 0) {
        // The thread's further parts are text answering the part before;
        // media and the poll belong to the first.
        payload.remove(u"media_ids");
        payload.remove(u"poll");
        payload.remove(u"scheduled_at");
        payload[u"in_reply_to_id"] = inReplyTo;
    }
    const QString key = index == 0 ? idempotencyKey_
                                   : idempotencyKey_ + QStringLiteral("-") + QString::number(index);
    const bool wasScheduled = scheduledAt_.isValid();
    const QDateTime when = scheduledAt_;
    client_->send(network::Endpoint::statuses::create(payload, key))
        .then(this, [this, index, parts, base, firstId, wasScheduled, when](
                        const network::Result<network::Response>& r) {
            if (!r) {
                const QString why = r.error().serverMessage.isEmpty() ? r.error().toString()
                                                                      : r.error().serverMessage;
                if (index == 0 && !wasScheduled && isOffline(static_cast<int>(r.error().kind))) {
                    // G47 — no network: the post waits in the outbox, with
                    // the key it was sent with.
                    setPosting(false);
                    queueCurrent();
                    return;
                }
                if (index > 0) {
                    // G49 — what was posted stays posted; the rest stays here,
                    // now answering the last part that made it.
                    body_ = parts.at(index);
                    threadParts_ = parts.mid(index + 1);
                    if (attachments_ != nullptr) {
                        attachments_->clear();
                    }
                    pollEnabled_ = false;
                    Q_EMIT pollChanged();
                    Q_EMIT threadChanged();
                    setPosting(false, tr("Posted %1 of %2. The rest are still here: %3")
                                          .arg(index).arg(parts.size()).arg(why));
                    saveDraft();
                    return;
                }
                setPosting(false, why);
                return;
            }
            const QString id = r->object().value(u"id").toString();
            const QString first = firstId.isEmpty() ? id : firstId;
            if (index + 1 < parts.size()) {
                replyToId_ = id;
                postPart(index + 1, id, parts, base, first);
                return;
            }
            if (!draftId_.isEmpty() && draftStore_ != nullptr) {
                draftStore_->remove(draftId_);
            }
            setPosting(false);
            if (wasScheduled) {
                Q_EMIT scheduledPostCreated(id, when);
            } else {
                Q_EMIT posted(first);
            }
            reset();
        });
}

void ComposerController::beginEdit(const QString& statusId)
{
    if (client_ == nullptr || statusId.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::statuses::fetch(statusId))
        .then(this, [this, statusId](const network::Result<network::Response>& status) {
            if (!status) {
                Q_EMIT notice(tr("Couldn't open the post for editing."));
                return;
            }
            const QJsonObject s = status->object();
            client_->send(network::Endpoint::statuses::source(statusId))
                .then(this, [this, statusId, s](const network::Result<network::Response>& source) {
                    if (!source) {
                        Q_EMIT notice(tr("Couldn't open the post for editing."));
                        return;
                    }
                    const QJsonObject src = source->object();
                    reset();
                    editingId_ = statusId;
                    body_ = src.value(u"text").toString();
                    spoiler_ = src.value(u"spoiler_text").toString();
                    contentWarning_ = !spoiler_.isEmpty();
                    visibility_ = s.value(u"visibility").toString(visibility_);
                    language_ = s.value(u"language").toString(language_);
                    sensitive_ = s.value(u"sensitive").toBool();
                    for (const QJsonValue& v : s.value(u"media_attachments").toArray()) {
                        const QJsonObject m = v.toObject();
                        attachments_->addExisting(
                            m.value(u"id").toString(),
                            QUrl(m.value(u"preview_url").toString(m.value(u"url").toString())),
                            m.value(u"description").toString(),
                            isVideoType(m.value(u"type").toString()));
                    }
                    const QJsonObject poll = s.value(u"poll").toObject();
                    if (!poll.isEmpty()) {
                        pollEnabled_ = true;
                        pollMultiple_ = poll.value(u"multiple").toBool();
                        pollOptions_.clear();
                        for (const QJsonValue& o : poll.value(u"options").toArray()) {
                            pollOptions_.append(o.toObject().value(u"title").toString());
                        }
                    }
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
    if (client_ == nullptr || statusId.isEmpty()) {
        return;
    }
    // Delete first, as the web app does: the media are kept and only free
    // to go into a new post once the old one no longer holds them.
    client_->send(network::Endpoint::statuses::redraft(statusId))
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
            for (const QJsonValue& v : s.value(u"media_attachments").toArray()) {
                const QJsonObject m = v.toObject();
                attachments_->addExisting(
                    m.value(u"id").toString(),
                    QUrl(m.value(u"preview_url").toString(m.value(u"url").toString())),
                    m.value(u"description").toString(), isVideoType(m.value(u"type").toString()));
            }
            const QJsonObject poll = s.value(u"poll").toObject();
            if (!poll.isEmpty()) {
                pollEnabled_ = true;
                pollMultiple_ = poll.value(u"multiple").toBool();
                pollOptions_.clear();
                for (const QJsonValue& o : poll.value(u"options").toArray()) {
                    pollOptions_.append(o.toObject().value(u"title").toString());
                }
            }
            idempotencyKey_ = newKey();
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
    if (hasContent() || !editingId_.isEmpty()) {
        saveDraft();
        reset();
    }
    quoting_ = QVariantMap{{QStringLiteral("statusId"), statusId},
                           {QStringLiteral("authorName"), authorName},
                           {QStringLiteral("excerpt"), excerpt.left(280)}};
    Q_EMIT quoteChanged();
    Q_EMIT bodyChanged();
    Q_EMIT openRequested();
}

void ComposerController::clearQuote()
{
    quoting_.clear();
    Q_EMIT quoteChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::setQuotePolicy(const QString& policy)
{
    static const QStringList allowed{QStringLiteral("public"), QStringLiteral("followers"),
                                     QStringLiteral("nobody")};
    if (allowed.contains(policy) && quotePolicy_ != policy) {
        quotePolicy_ = policy;
        Q_EMIT quoteChanged();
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
    client_->send(e).then(this, [this, title](const network::Result<network::Response>& r) {
        if (!r) {
            Q_EMIT notice(tr("Couldn't add the GIF"));
            return;
        }
        const QJsonObject m = r->object();
        attachments_->addExisting(m.value(u"id").toString(),
                                  QUrl(m.value(u"preview_url").toString(m.value(u"url").toString())),
                                  m.value(u"description").toString(title), true);
    });
}

// -- Threads -------------------------------------------------------------------

void ComposerController::setNumberThread(bool on)
{
    if (numberThread_ != on) {
        numberThread_ = on;
        Q_EMIT threadChanged();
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
        Q_EMIT threadChanged();
        Q_EMIT bodyChanged();
        scheduleAutosave();
    }
}

void ComposerController::setThreadPart(int index, const QString& text)
{
    if (index >= 0 && index < threadParts_.size() && threadParts_.at(index) != text) {
        threadParts_[index] = text;
        idempotencyKey_ = newKey();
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
    if (client_ == nullptr) {
        return;
    }
    scheduledLoading_ = true;
    Q_EMIT scheduledPostsChanged();
    client_->send(network::Endpoint::scheduled::all())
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
    if (client_ == nullptr) {
        return;
    }
    if (when.toUTC() < QDateTime::currentDateTimeUtc().addSecs(kMinScheduleSeconds)) {
        Q_EMIT notice(tr("Choose a time at least five minutes from now."));
        return;
    }
    client_->send(network::Endpoint::scheduled::reschedule(id, when))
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
    if (client_ == nullptr) {
        return;
    }
    client_->send(network::Endpoint::scheduled::cancel(id))
        .then(this, [this](const network::Result<network::Response>&) { refreshScheduled(); });
}

void ComposerController::postScheduledNow(const QString& id)
{
    if (client_ == nullptr) {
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
    client_->send(network::Endpoint::scheduled::cancel(id))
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
            client_->send(network::Endpoint::statuses::create(payload, newKey()))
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

// -- Clipboard and text cards -----------------------------------------------------

QUrl ComposerController::temporaryImageUrl() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return QUrl::fromLocalFile(QDir(dir).filePath(
        QStringLiteral("aloha-%1.png").arg(QUuid::createUuid().toString(QUuid::Id128))));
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
