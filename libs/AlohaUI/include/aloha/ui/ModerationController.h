// SPDX-License-Identifier: MIT
#pragma once

// 11 §2 — the safety surface. Report, block, mute, and the three lists that
// let a person see and undo what they have done. The rules this encodes are
// product rules, not implementation detail:
//
//  - Blocking and muting are different and are never conflated in wording.
//  - Forwarding a report to a remote instance is offered only when the
//    account is remote, and is off by default: it sends the report to a
//    server the person has no relationship with.
//  - A report is final from the person's side. There is no undo, so the sheet
//    confirms rather than firing on the first click.

#include "aloha/network/ApiClient.h"
#include "aloha/ui/AccountListModel.h"

#include <QObject>

namespace aloha::ui {

class ModerationController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool reportOpen READ reportOpen NOTIFY reportChanged)
    Q_PROPERTY(QString reportHandle READ reportHandle NOTIFY reportChanged)
    Q_PROPERTY(bool reportIsRemote READ reportIsRemote NOTIFY reportChanged)
    Q_PROPERTY(QString reportComment READ reportComment WRITE setReportComment
                   NOTIFY reportChanged)
    Q_PROPERTY(QString reportCategory READ reportCategory WRITE setReportCategory
                   NOTIFY reportChanged)
    Q_PROPERTY(bool reportForward READ reportForward WRITE setReportForward
                   NOTIFY reportChanged)
    Q_PROPERTY(bool reportSending READ reportSending NOTIFY reportChanged)
    Q_PROPERTY(QStringList reportCategories READ reportCategories CONSTANT)
    Q_PROPERTY(QVariantList serverRules READ serverRules NOTIFY reportChanged)
    Q_PROPERTY(QStringList selectedRuleIds READ selectedRuleIds NOTIFY reportChanged)
    Q_PROPERTY(int reportCommentLimit READ reportCommentLimit CONSTANT)

    Q_PROPERTY(AccountListModel* blocked READ blocked CONSTANT)
    Q_PROPERTY(AccountListModel* muted READ muted CONSTANT)
    Q_PROPERTY(QStringList blockedDomains READ blockedDomains NOTIFY domainsChanged)

public:
    explicit ModerationController(QObject* parent = nullptr);

    void setClient(network::ApiClient*);
    /// The server's own rules, for the "violation" category. Fetched with
    /// the instance, not by this class.
    void setServerRules(const QVariantList&);

    [[nodiscard]] bool reportOpen() const { return reportOpen_; }
    [[nodiscard]] QString reportHandle() const { return reportHandle_; }
    [[nodiscard]] bool reportIsRemote() const { return reportIsRemote_; }
    [[nodiscard]] QString reportComment() const { return comment_; }
    void setReportComment(const QString&);
    [[nodiscard]] QString reportCategory() const { return category_; }
    void setReportCategory(const QString&);
    [[nodiscard]] bool reportForward() const { return forward_; }
    void setReportForward(bool);
    [[nodiscard]] bool reportSending() const { return sending_; }
    /// spam · legal · violation · other, as the Mastodon API defines them.
    [[nodiscard]] static QStringList reportCategories();
    [[nodiscard]] QVariantList serverRules() const { return serverRules_; }
    [[nodiscard]] QStringList selectedRuleIds() const { return ruleIds_; }
    /// Mastodon truncates a comment past 1000 characters without saying so.
    [[nodiscard]] static constexpr int reportCommentLimit() { return 1000; }

    [[nodiscard]] AccountListModel* blocked() { return &blocked_; }
    [[nodiscard]] AccountListModel* muted() { return &muted_; }
    [[nodiscard]] QStringList blockedDomains() const { return blockedDomains_; }

    /// Opens the sheet. `statusIds` are the posts being reported about —
    /// empty for a report about the account alone.
    Q_INVOKABLE void beginReport(const QString& accountId, const QString& handle,
                                 const QStringList& statusIds = {});
    Q_INVOKABLE void toggleRule(const QString& ruleId);
    Q_INVOKABLE void submitReport();
    Q_INVOKABLE void cancelReport();

    Q_INVOKABLE void loadBlocked();
    Q_INVOKABLE void loadMuted();
    Q_INVOKABLE void loadBlockedDomains();
    /// 11 §2 — blocking a whole domain is the heaviest action here and is
    /// confirmed in the UI before it reaches this.
    Q_INVOKABLE void blockDomain(const QString& domain);
    Q_INVOKABLE void unblockDomain(const QString& domain);

Q_SIGNALS:
    void reportChanged();
    void domainsChanged();
    void reportSubmitted();
    void failed(const QString& reason);

private:
    network::ApiClient* client_ = nullptr;
    AccountListModel blocked_;
    AccountListModel muted_;
    QVariantList serverRules_;
    QStringList blockedDomains_;
    QStringList ruleIds_;
    QStringList statusIds_;
    QString reportAccountId_;
    QString reportHandle_;
    QString comment_;
    QString category_ = QStringLiteral("other");
    bool reportOpen_ = false;
    bool reportIsRemote_ = false;
    bool forward_ = false;
    bool sending_ = false;
};

}  // namespace aloha::ui
