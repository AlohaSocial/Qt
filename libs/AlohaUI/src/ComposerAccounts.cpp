// SPDX-License-Identifier: GPL-3.0-or-later
// The composer's author: moving a post to another of the person's accounts,
// and posting as a team (07 §1; Apple's ComposerView+Account).
#include "aloha/ui/ComposerController.h"

#include "aloha/models/Json.h"
#include "aloha/network/Endpoint.h"
#include "aloha/store/DraftRepository.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace aloha::ui {

namespace {

QString hostOf(const QString& handle) { return handle.section(u'@', 1, 1); }

/// "@bob" as `host` knows him, for a reader on another server.
QString qualifiedMentions(QString text, const QString& host, const QString& newHost)
{
    if (host.isEmpty() || host.compare(newHost, Qt::CaseInsensitive) == 0) {
        return text;
    }
    static const QRegularExpression bare(
        QStringLiteral(R"((?<![\w@/.])@(\w(?:[\w.-]*\w)?)(?![\w@]))"),
        QRegularExpression::UseUnicodePropertiesOption);
    return text.replace(bare, QStringLiteral("@\\1@") + host);
}

}  // namespace

QVariantList ComposerController::accounts() const
{
    QVariantList out;
    if (accounts_ == nullptr) {
        return out;
    }
    for (const PostingAccount& a : accounts_->all()) {
        // One waiting for a fresh sign-in would only fail.
        if (a.signedIn || a.id == author_.id) {
            out.append(QVariantMap{{QStringLiteral("id"), a.id},
                                   {QStringLiteral("handle"), a.handle},
                                   {QStringLiteral("name"), a.name},
                                   {QStringLiteral("avatar"), a.avatar}});
        }
    }
    return out;
}

QString ComposerController::accountProblem() const
{
    if (!editingId_.isEmpty()) {
        return tr("An edit stays with the account that posted it.");
    }
    if (posting_ || switching_ || threadPosted_ > 0) {
        return tr("This post can't move to another account right now.");
    }
    if (!attachments_->canMove()) {
        return tr("Remove the media to post from another account.");
    }
    return {};
}

void ComposerController::postFrom(const QString& accountId)
{
    if (accounts_ == nullptr || accountId == author_.id) {
        return;
    }
    if (const QString problem = accountProblem(); !problem.isEmpty()) {
        Q_EMIT accountError(problem);
        return;
    }
    const auto target = accounts_->find(accountId);
    if (!target || !target->signedIn) {
        Q_EMIT accountError(tr("Couldn't switch accounts."));
        return;
    }
    switching_ = true;
    const int request = ++switchRequest_;
    Q_EMIT authorChanged();
    Q_EMIT bodyChanged();
    const auto stay = [this](const QString& why) {
        switching_ = false;
        Q_EMIT authorChanged();
        Q_EMIT bodyChanged();
        Q_EMIT accountError(why);
    };
    // A post's id means nothing on another server: it is looked up by its
    // address. Nothing to look up is found at once.
    const auto find = [this, request, target = *target, stay](
                          bool wanted, const QString& url, const std::function<void(QString)>& found) {
        if (!wanted) {
            found({});
            return;
        }
        const QString notThere = tr("This post can't be found from %1.").arg(u'@' + target.handle);
        if (url.isEmpty()) {
            stay(notThere);
            return;
        }
        target.client->send(network::Endpoint::misc::search(url, QStringLiteral("statuses"), true, 1))
            .then(this, [this, request, stay, notThere, found](
                            const network::Result<network::Response>& r) {
                if (request != switchRequest_) {
                    return;
                }
                const QString id = r ? models::readId(r->object().value(u"statuses").toArray()
                                                          .first().toObject().value(u"id"))
                                     : QString();
                if (id.isEmpty()) {
                    stay(r ? notThere : tr("Couldn't switch accounts."));
                    return;
                }
                found(id);
            });
    };
    const QString quoted = quoting_.value(QStringLiteral("url")).toString();
    find(replying(), replyToUrl_, [=, this, target = *target](const QString& replyId) {
        find(!quoting_.isEmpty(), quoted, [=, this](const QString& quoteId) {
            moveTo(target, replyId, quoteId);
        });
    });
}

void ComposerController::moveTo(const PostingAccount& target, const QString& replyId,
                                const QString& quoteId)
{
    switching_ = false;
    // Something was attached, or the post sent, while the server was asked.
    if (const QString problem = accountProblem(); !problem.isEmpty()) {
        Q_EMIT authorChanged();
        Q_EMIT accountError(problem);
        return;
    }
    const QString from = hostOf(author_.handle);
    const QString to = hostOf(target.handle);
    const bool nextcloud = target.capabilities.isNextcloudSocial();
    const bool written = hasContent();
    const QString given = qualifiedMentions(givenBody_, from, to);
    const QString givenSpoiler = givenSpoiler_;
    const QString old = draftId_;

    store::Draft d = toDraft();
    d.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    d.idempotencyKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    d.accountId = target.id;
    d.body = qualifiedMentions(d.body, from, to);
    QJsonArray parts;
    for (const QString& part : std::as_const(threadParts_)) {
        parts.append(qualifiedMentions(part, from, to));
    }
    d.extra[u"threadParts"] = parts;
    d.inReplyToId = replyId;
    if (!quoteId.isEmpty()) {
        QJsonObject quote = d.extra.value(u"quote").toObject();
        quote[u"statusId"] = quoteId;
        d.extra[u"quote"] = quote;
    }
    // A place is one that server knows, and a team is one of its groups.
    d.extra.remove(u"place");
    d.extra.remove(u"postAs");
    if (!nextcloud) {
        d.extra.remove(u"replyPolicy");
        d.extra.remove(u"aiGenerated");
    }
    // The files go up again, as the other account's.
    QJsonArray media;
    for (const QJsonValue& v : QJsonDocument::fromJson(d.mediaJson.toUtf8()).array()) {
        QJsonObject o = v.toObject();
        o.remove(u"id");
        o.remove(u"url");
        o.remove(u"processing");
        media.append(o);
    }
    d.mediaJson = QString::fromUtf8(QJsonDocument(media).toJson(QJsonDocument::Compact));

    if (written && draftStore_ != nullptr) {
        draftStore_->save(d);
    }
    fill(d);
    if (!written) {
        draftId_.clear();
    }
    givenBody_ = given;
    givenSpoiler_ = givenSpoiler;
    if (!old.isEmpty() && draftStore_ != nullptr) {
        draftStore_->remove(old);
    }
    Q_EMIT authorChanged();
    Q_EMIT bodyChanged();
}

void ComposerController::loadTeams()
{
    if (client_ == nullptr || !author_.capabilities.isNextcloudSocial()
        || teamsOf_ == author_.id) {
        return;
    }
    teamsOf_ = author_.id;
    network::Endpoint e;
    e.path = QStringLiteral("api/v1.1/teams");
    client_->send(e).then(this, [this, id = author_.id](const network::Result<network::Response>& r) {
        if (id != author_.id) {
            return;
        }
        if (!r) {
            teamsOf_.clear();   // asked again the next time
            return;
        }
        teams_.clear();
        for (const QJsonValue& v : r->object().value(u"teams").toArray()) {
            const QJsonObject a = v.toObject();
            const QString handle = a.value(u"acct").toString(a.value(u"username").toString());
            if (handle.isEmpty()) {
                continue;
            }
            const QString name = a.value(u"display_name").toString();
            teams_.append(QVariantMap{{QStringLiteral("handle"), handle},
                                      {QStringLiteral("name"), name.isEmpty() ? handle : name},
                                      {QStringLiteral("avatar"), a.value(u"avatar_static").toString()}});
        }
        Q_EMIT teamsChanged();
    });
}

}  // namespace aloha::ui
