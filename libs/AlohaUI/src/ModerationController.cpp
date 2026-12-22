// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ModerationController.h"

#include "aloha/ui/ReplyGuard.h"

#include <QJsonArray>
#include <QJsonObject>

namespace aloha::ui {

ModerationController::ModerationController(QObject* parent) : QObject(parent)
{
    connect(&blocked_, &AccountListModel::actionFailed, this,
            &ModerationController::failed);
    connect(&muted_, &AccountListModel::actionFailed, this,
            &ModerationController::failed);
}

void ModerationController::setClient(network::ApiClient* client)
{
    client_ = client;
    blocked_.setClient(client);
    muted_.setClient(client);
    blockedDomains_.clear();
    Q_EMIT domainsChanged();
}

void ModerationController::setServerRules(const QVariantList& rules)
{
    serverRules_ = rules;
    Q_EMIT reportChanged();
}

QStringList ModerationController::reportCategories()
{
    return {QStringLiteral("spam"), QStringLiteral("legal"),
            QStringLiteral("violation"), QStringLiteral("other")};
}

void ModerationController::setReportComment(const QString& text)
{
    const QString clipped = text.left(reportCommentLimit());
    if (comment_ == clipped) {
        return;
    }
    comment_ = clipped;
    Q_EMIT reportChanged();
}

void ModerationController::setReportCategory(const QString& category)
{
    if (!reportCategories().contains(category) || category_ == category) {
        return;
    }
    category_ = category;
    if (category_ != QLatin1String("violation")) {
        // Rule ids only mean anything under "violation"; sending them
        // otherwise is a 422 on Mastodon and ignored on Nextcloud Social.
        ruleIds_.clear();
    }
    Q_EMIT reportChanged();
}

void ModerationController::setReportForward(bool value)
{
    // 11 §2 — forwarding to an instance the person has no relationship with
    // is never silently on, and is meaningless for a local account.
    const bool wanted = value && reportIsRemote_;
    if (forward_ == wanted) {
        return;
    }
    forward_ = wanted;
    Q_EMIT reportChanged();
}

void ModerationController::beginReport(const QString& accountId,
                                       const QString& handle,
                                       const QStringList& statusIds)
{
    reportAccountId_ = accountId;
    reportHandle_    = handle;
    statusIds_       = statusIds;
    // A handle carrying a host is a remote account; a local one is bare.
    reportIsRemote_  = handle.count(u'@') > 1 || handle.mid(1).contains(u'@');
    comment_.clear();
    category_ = QStringLiteral("other");
    ruleIds_.clear();
    forward_ = false;
    sending_ = false;
    reportOpen_ = !accountId.isEmpty();
    Q_EMIT reportChanged();
}

void ModerationController::toggleRule(const QString& ruleId)
{
    if (ruleIds_.contains(ruleId)) {
        ruleIds_.removeAll(ruleId);
    } else {
        ruleIds_.append(ruleId);
    }
    Q_EMIT reportChanged();
}

void ModerationController::cancelReport()
{
    alsoBlock_ = false;
    alsoMute_ = false;
    reportOpen_ = false;
    reportAccountId_.clear();
    reportHandle_.clear();
    statusIds_.clear();
    comment_.clear();
    ruleIds_.clear();
    sending_ = false;
    Q_EMIT reportChanged();
}

void ModerationController::leaveAccount()
{
    ++generation_;
    cancelReport();
    blocked_.clear();
    muted_.clear();
    if (!blockedDomains_.isEmpty()) {
        blockedDomains_.clear();
        Q_EMIT domainsChanged();
    }
}

void ModerationController::submitReport()
{
    if (client_ == nullptr || reportAccountId_.isEmpty() || sending_) {
        return;
    }
    sending_ = true;
    Q_EMIT reportChanged();

    client_->send(network::Endpoint::moderation::report(
                      reportAccountId_, statusIds_, comment_, forward_, category_,
                      ruleIds_))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            sending_ = false;
            if (!r) {
                // The sheet stays open with everything intact: a report is
                // not something to make a person retype.
                Q_EMIT reportChanged();
                Q_EMIT failed(r.error().serverMessage.isEmpty()
                                  ? r.error().toString()
                                  : r.error().serverMessage);
                return;
            }
            const QString account = reportAccountId_;
            const bool block = alsoBlock_;
            const bool mute = alsoMute_;
            cancelReport();
            Q_EMIT reportSubmitted();
            if ((block || mute) && client_ != nullptr && !account.isEmpty()) {
                const auto endpoint = block ? network::Endpoint::accounts::block(account, true)
                                            : network::Endpoint::accounts::mute(account, true, 0);
                client_->send(endpoint).then(this, whileCurrent(generation_, [this, block, account](
                                                       const network::Result<network::Response>& done) {
                    if (done) {
                        Q_EMIT accountModerated(block ? QStringLiteral("block") : QStringLiteral("mute"),
                                                account);
                    }
                }));
            }
        }));
}

void ModerationController::loadBlocked()
{
    if (client_ != nullptr) {
        blocked_.load(network::Endpoint::moderation::blocks());
    }
}

void ModerationController::loadMuted()
{
    if (client_ != nullptr) {
        muted_.load(network::Endpoint::moderation::mutes());
    }
}

void ModerationController::loadBlockedDomains()
{
    if (client_ == nullptr) {
        return;
    }
    client_->send(network::Endpoint::moderation::domainBlocks())
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                return;   // absent on a server without the route
            }
            QStringList domains;
            for (const QJsonValue& value : r->array()) {
                const QString domain = value.toString();
                if (!domain.isEmpty()) {
                    domains.append(domain);
                }
            }
            domains.sort(Qt::CaseInsensitive);
            blockedDomains_ = domains;
            Q_EMIT domainsChanged();
        }));
}

void ModerationController::blockDomain(const QString& domain)
{
    const QString trimmed = domain.trimmed().toLower();
    if (client_ == nullptr || trimmed.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::moderation::blockDomain(trimmed))
        .then(this, whileCurrent(generation_, [this, trimmed](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty()
                                  ? r.error().toString()
                                  : r.error().serverMessage);
                return;
            }
            if (!blockedDomains_.contains(trimmed)) {
                blockedDomains_.append(trimmed);
                blockedDomains_.sort(Qt::CaseInsensitive);
                Q_EMIT domainsChanged();
            }
        }));
}

void ModerationController::unblockDomain(const QString& domain)
{
    if (client_ == nullptr || domain.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::moderation::unblockDomain(domain))
        .then(this, whileCurrent(generation_, [this, domain](const network::Result<network::Response>& r) {
            if (!r) {
                Q_EMIT failed(r.error().serverMessage.isEmpty()
                                  ? r.error().toString()
                                  : r.error().serverMessage);
                return;
            }
            // Unblocking a domain does not restore the follows it severed,
            // and nothing here pretends it did.
            blockedDomains_.removeAll(domain);
            Q_EMIT domainsChanged();
        }));
}

}  // namespace aloha::ui
