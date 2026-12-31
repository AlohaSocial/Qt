// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G104 — keeps an account's drafts in step with the "Aloha Social/Drafts"
// folder of its own Nextcloud, where the web and the other Aloha apps
// keep them too. What is done about each draft is decided in DraftFile; here
// is when, over WebDAV, and how it went. One run at a time, one request at a time: the folder is
// small, and the order is what keeps text from being lost.

#include "aloha/ui/DraftFile.h"

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

namespace aloha::ui {

class DraftSync : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    /// Why the last run did not go through; empty when it did.
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QDateTime lastSynced READ lastSynced NOTIFY changed)

public:
    /// A request for a path in the person's Files, signed in.
    using Request = std::function<QNetworkRequest(const QString& path)>;

    explicit DraftSync(QNetworkAccessManager* nam, QObject* parent = nullptr);
    ~DraftSync() override;

    /// Whose drafts, and where. An empty account stops it: a run under way
    /// ends there, and nothing it still hears is saved to the next account.
    void setAccount(const QString& accountId, store::DraftRepository* drafts, const Request& request);
    /// The draft being written, which is left alone: the composer saves what
    /// it shows, and that would land on top of what came from elsewhere.
    void setOpenDraft(std::function<QString()> openDraft) { openDraft_ = std::move(openDraft); }
    /// Goes on from here with no memory of what was agreed (the account is
    /// removed from this device).
    static void forget(const QString& accountId);

    [[nodiscard]] bool running() const { return run_ != nullptr; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QDateTime lastSynced() const { return lastSynced_; }

    Q_INVOKABLE void sync();
    void setDelay(int ms) { soon_.setInterval(ms); }

Q_SIGNALS:
    void changed();

private:
    struct Run;
    using Then = std::function<void(QNetworkReply*, int status)>;
    void send(const QByteArray& verb, const QString& path, const QByteArray& body,
              const QList<std::pair<QByteArray, QByteArray>>& headers, const Then& then);
    void list(bool folderMade);
    void readNext();
    void carryOut();
    void next();
    void agree(const QString& id, const std::optional<DraftAgreed>& agreed);
    void finish(const QString& error);
    void storeLedger() const;

    QNetworkAccessManager* nam_;
    QString accountId_;
    store::DraftRepository* drafts_ = nullptr;
    Request request_;
    std::function<QString()> openDraft_;
    DraftLedger ledger_;
    std::unique_ptr<Run> run_;
    /// A burst of saves is one sync and not ten.
    QTimer soon_;
    bool again_ = false;
    bool writing_ = false;
    QString error_;
    QDateTime lastSynced_;
};

}  // namespace aloha::ui
