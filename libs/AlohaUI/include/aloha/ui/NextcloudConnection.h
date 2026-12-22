// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G102 — the Nextcloud underneath the Social account, connected with Login
// Flow v2: the browser asks the person, the app polls for the answer and
// keeps an app password in the system's keychain. Through it: WebDAV for
// Files (G53 browse, G103 save, G104 draft sync) and OCS for Talk (G71).

#include "aloha/store/DraftRepository.h"
#include "aloha/ui/DraftSync.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>

namespace aloha::ui {

class NextcloudConnection : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool connecting READ connecting NOTIFY changed)
    Q_PROPERTY(QString server READ server NOTIFY changed)
    Q_PROPERTY(QString user READ user NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /// The listing of the folder last asked for: [{path, name, folder, size, type}]
    Q_PROPERTY(QVariantList listing READ listing NOTIFY listingChanged)
    Q_PROPERTY(QString listingPath READ listingPath NOTIFY listingChanged)
    Q_PROPERTY(bool syncDrafts READ syncDrafts WRITE setSyncDrafts NOTIFY changed)
    Q_PROPERTY(QObject* draftSync READ draftSync CONSTANT)
    /// G97–G99 — the Nextcloud Assistant (TaskProcessing), asked only when
    /// the person presses Rewrite, Describe or Summarize. Off until switched
    /// on in Settings → Nextcloud.
    Q_PROPERTY(bool assistantEnabled READ assistantEnabled WRITE setAssistantEnabled NOTIFY changed)
    Q_PROPERTY(QStringList assistantTasks READ assistantTasks NOTIFY assistantChanged)
    /// [{name, value}] for core:text2text:changetone, as the provider offers.
    Q_PROPERTY(QVariantList toneChoices READ toneChoices NOTIFY assistantChanged)

public:
    explicit NextcloudConnection(QNetworkAccessManager* nam, QObject* parent = nullptr);
    /// Which Social account this is for; its connection is read back from
    /// the keychain.
    void setAccount(const QString& accountId, const QUrl& suggestedServer,
                    store::DraftRepository* drafts);
    /// For tests and the browser launch.
    void setUrlOpener(std::function<void(const QUrl&)> open) { open_ = std::move(open); }

    [[nodiscard]] bool connected() const { return !appPassword_.isEmpty(); }
    [[nodiscard]] bool connecting() const { return polling_.isActive(); }
    [[nodiscard]] QString server() const { return server_.toString(); }
    [[nodiscard]] QUrl serverUrl() const { return server_; }
    [[nodiscard]] QString user() const { return user_; }
    [[nodiscard]] QString appPassword() const { return appPassword_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QVariantList listing() const { return listing_; }
    [[nodiscard]] QString listingPath() const { return listingPath_; }
    [[nodiscard]] bool syncDrafts() const { return syncDrafts_; }
    void setSyncDrafts(bool);

    /// Starts Login Flow v2 against `server` (empty: the suggested one).
    Q_INVOKABLE void connectTo(const QString& server = {});
    Q_INVOKABLE void cancel();
    /// Revokes the app password and forgets the connection.
    Q_INVOKABLE void disconnectFromServer();
    /// An account leaves this computer: its Nextcloud app password, which
    /// reaches Files, Talk and the rest of that Nextcloud, is revoked there
    /// (best effort) and taken out of the keychain — whether or not it is the
    /// account showing.
    void forgetAccount(const QString& accountId);

    /// G53 — the folder's contents into `listing`.
    Q_INVOKABLE void list(const QString& path);
    /// G103 — downloads `url` and puts it in "Aloha Social/Saved".
    Q_INVOKABLE void saveToFiles(const QUrl& url);
    /// G71 — a public Talk room; `done(link)` with its address.
    Q_INVOKABLE void createTalkRoom(const QString& name);
    /// G104 — how keeping the drafts in step is going.
    [[nodiscard]] QObject* draftSync() { return &draftSync_; }
    /// The draft open in the composer, which sync leaves alone.
    void setOpenDraft(std::function<QString()> openDraft) { draftSync_.setOpenDraft(std::move(openDraft)); }

    [[nodiscard]] bool assistantEnabled() const { return assistantEnabled_; }
    void setAssistantEnabled(bool on);
    [[nodiscard]] QStringList assistantTasks() const { return assistantTasks_; }
    [[nodiscard]] QVariantList toneChoices() const { return toneChoices_; }
    /// Whether a task type can be asked for now (connected, on, offered).
    Q_INVOKABLE [[nodiscard]] bool assistantCan(const QString& type) const;
    /// A text task ("core:text2text:proofread", …): `input` plus any extra
    /// inputs (`tone`). Returns a request number; assistantFinished answers.
    Q_INVOKABLE int runAssistant(const QString& type, const QString& input,
                                 const QVariantMap& extra = {});
    /// G98 — a description of a local picture: it is uploaded to
    /// Aloha Social/Assistant, asked about with core:analyze-images, and
    /// deleted again.
    Q_INVOKABLE int describeImage(const QUrl& localFile);
    Q_INVOKABLE void refreshAssistant();
    /// Pure: the task types and the tone choices out of /tasktypes.
    static void parseTaskTypes(const QJsonObject& data, QStringList* types, QVariantList* tones);

    /// Pure: a WebDAV PROPFIND multistatus as listing rows, the folder itself
    /// left out. Exposed for tests.
    [[nodiscard]] static QVariantList parseListing(const QByteArray& xml, const QString& davRoot,
                                                   const QString& folder);

Q_SIGNALS:
    void changed();
    void listingChanged();
    void talkRoomCreated(const QString& link);
    void message(const QString& text);
    void assistantChanged();
    void assistantFinished(int request, bool ok, const QString& text, const QString& error);

private:
    QNetworkRequest request(const QString& davPath) const;
    [[nodiscard]] QString davRoot() const;
    void poll();
    void store();
    void ensureFolder(const QStringList& parts, std::function<void()> then);
    void put(const QString& path, const QByteArray& bytes, std::function<void(bool)> then);

    QNetworkAccessManager* nam_;
    std::function<void(const QUrl&)> open_;
    QString accountId_;
    QUrl suggested_;
    QUrl server_;
    QString user_;
    QString appPassword_;
    QString error_;
    QTimer polling_;
    QUrl pollEndpoint_;
    QString pollToken_;
    int pollsLeft_ = 0;
    QVariantList listing_;
    QString listingPath_;
    bool syncDrafts_ = false;
    store::DraftRepository* drafts_ = nullptr;
    DraftSync draftSync_;
    void updateDraftSync();
    [[nodiscard]] QNetworkRequest ocsRequest(const QString& path) const;
    void schedule(int request, const QString& type, const QJsonObject& input,
                  std::function<void()> cleanup = {});
    void pollTask(int request, qint64 taskId, int triesLeft, std::function<void()> cleanup);
    bool assistantEnabled_ = false;
    QStringList assistantTasks_;
    QVariantList toneChoices_;
    QString assistantFor_;
    int nextRequest_ = 1;
};

}  // namespace aloha::ui
