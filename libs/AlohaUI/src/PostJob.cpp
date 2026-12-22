// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/PostJob.h"

#include "aloha/models/ComposerText.h"
#include "aloha/models/Json.h"
#include "aloha/network/Endpoint.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace aloha::ui {

QString postText(const QString& text, int index, int total, bool numbered, bool madeWithAi)
{
    QString out = text;
    if (numbered && total > 1) {
        out += QStringLiteral("\n\n%1/%2").arg(index + 1).arg(total);
    }
    if (madeWithAi) {
        // The marks the server itself recognises (AiGeneratedMarker).
        static const QRegularExpression marked(
            QStringLiteral(R"((^|[^\w#])#(aigenerated|madewithai|genai|ai)(?!\w))"),
            QRegularExpression::CaseInsensitiveOption
                | QRegularExpression::UseUnicodePropertiesOption);
        if (!marked.match(out).hasMatch()) {
            out += out.trimmed().isEmpty() ? QStringLiteral("#AIgenerated")
                                           : QStringLiteral("\n\n#AIgenerated");
        }
    }
    return out;
}

QStringList draftParts(const store::Draft& d)
{
    QStringList parts{d.body};
    for (const QJsonValue& v : d.extra.value(u"threadParts").toArray()) {
        if (!v.toString().trimmed().isEmpty()) {
            parts.append(v.toString());
        }
    }
    return parts;
}

int partsPosted(const store::Draft& d)
{
    return std::max(0, d.extra.value(u"threadPosted").toInt());
}

QJsonObject postPayload(const store::Draft& d)
{
    const QStringList parts = draftParts(d);
    const int posted = partsPosted(d);
    QJsonObject payload;
    // 07 §2 — the games are played here, once, at the moment of posting, so
    // what travels is plain text and nothing can be re-rolled afterwards.
    payload[u"status"] = models::ComposerText::playGames(
        postText(d.body, posted, posted + static_cast<int>(parts.size()),
                 d.extra.value(u"numberThread").toBool(true),
                 d.extra.value(u"aiGenerated").toBool()));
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
        if (const QString id = m.toObject().value(u"id").toString(); !id.isEmpty()) {
            ids.append(id);
        }
    }
    if (!ids.isEmpty()) {
        payload[u"media_ids"] = ids;
    }
    if (!d.pollJson.isEmpty()) {
        payload[u"poll"] = QJsonDocument::fromJson(d.pollJson.toUtf8()).object();
    }

    // G35 — the post quoted, and who may quote this one.
    const QString quoted = d.extra.value(u"quote").toObject().value(u"statusId").toString();
    if (!quoted.isEmpty()) {
        payload[u"quoted_status_id"] = quoted;
    }
    if (const QString policy = d.extra.value(u"quotePolicy").toString();
        !policy.isEmpty() && policy != QLatin1String("public")) {
        payload[u"quote_approval_policy"] = policy;
    }
    // G56 — Nextcloud Social's own fields, sent only when chosen.
    if (const QString policy = d.extra.value(u"replyPolicy").toString(); !policy.isEmpty()) {
        payload[u"reply_policy"] = policy;
    }
    if (const int place = models::readId(d.extra.value(u"place").toObject().value(u"id")).toInt();
        place > 0) {
        payload[u"place_id"] = place;
    }
    if (const QString postAs = d.extra.value(u"postAs").toString(); !postAs.isEmpty()) {
        payload[u"post_as"] = postAs;
    }

    if (d.scheduledAt.isValid()) {
        // The server wants ISO 8601 in UTC; a local-time string is accepted
        // by Mastodon and silently reinterpreted, which is how a post ends
        // up an hour out.
        payload[u"scheduled_at"] = d.scheduledAt.toUTC().toString(Qt::ISODate);
    }
    return payload;
}

QString postKey(const store::Draft& d)
{
    const int posted = partsPosted(d);
    return posted == 0 ? d.idempotencyKey
                       : d.idempotencyKey + QStringLiteral("-") + QString::number(posted);
}

store::Draft draftAfterPart(const store::Draft& d, const QString& postedId)
{
    store::Draft next = d;
    QStringList parts = draftParts(d);
    parts.removeFirst();
    next.body = parts.isEmpty() ? QString() : parts.takeFirst();
    if (!postedId.isEmpty()) {
        next.inReplyToId = postedId;
        // The thread answers itself from here on.
        next.extra[u"replyToHandle"] = QString();
        next.extra[u"replyToExcerpt"] = d.body.simplified().left(140);
        next.extra.remove(u"replyToUrl");
    }
    next.extra[u"threadParts"] = QJsonArray::fromStringList(parts);
    next.extra[u"threadPosted"] = partsPosted(d) + 1;
    // Media, the poll and the quote belong to the first part.
    next.mediaJson = QStringLiteral("[]");
    next.pollJson.clear();
    next.scheduledAt = {};
    next.extra.remove(u"quote");
    return next;
}

PostJob::PostJob(network::ApiClient* client, const store::Draft& draft, QObject* parent)
    : QObject(parent), client_(client), draft_(draft),
      total_(partsPosted(draft) + static_cast<int>(draftParts(draft).size()))
{
}

void PostJob::start() { sendNext(); }

void PostJob::finish(Outcome outcome)
{
    Q_EMIT finished(outcome);
    deleteLater();
}

void PostJob::sendNext()
{
    if (client_ == nullptr) {
        finish(Outcome::Later);
        return;
    }
    client_->send(network::Endpoint::statuses::create(postPayload(draft_), postKey(draft_)))
        .then(this, [this](const network::Result<network::Response>& r) {
            using Kind = network::ApiError::Kind;
            if (r) {
                const QString id = models::readId(r->object().value(u"id"));
                if (firstId_.isEmpty()) {
                    firstId_ = id;
                }
                ++sent_;
                hasRest_ = draftParts(draft_).size() > 1;
                if (!hasRest_) {
                    finish(Outcome::Sent);
                    return;
                }
                draft_ = draftAfterPart(draft_, id);
                Q_EMIT partSent();
                sendNext();
                return;
            }
            const network::ApiError& e = r.error();
            reason_ = e.serverMessage.isEmpty() ? e.toString() : e.serverMessage;
            if (e.heldForReview) {
                // The server has it; sending it again would make a second one.
                hasRest_ = draftParts(draft_).size() > 1;
                if (hasRest_) {
                    draft_ = draftAfterPart(draft_, QString());
                }
                finish(Outcome::Held);
            } else if (e.kind == Kind::Transport) {
                finish(Outcome::Offline);
            } else if (e.isRetryable() || e.requiresReauthentication()) {
                finish(Outcome::Later);
            } else {
                finish(Outcome::Refused);
            }
        });
}

}  // namespace aloha::ui
