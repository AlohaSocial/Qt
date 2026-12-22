// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §5 — what the buttons on a desktop notification do: Reply, Like, Boost
// and Mark as read, without opening a window.
//
// A notification stays on screen after the person has switched accounts, so
// each one says whose it is and the answer goes out as that account, with a
// client of its own — never as whoever is shown now.
//
// Words typed into a notification exist nowhere else. When they cannot be
// sent they are kept as a draft and handed back in a notification.

#include "aloha/models/Status.h"
#include "aloha/platform/NotificationService.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>

class QNetworkAccessManager;

namespace aloha::network {
class ApiClient;
}
namespace aloha::store {
class AccountRepository;
class DraftRepository;
}  // namespace aloha::store

namespace aloha::ui {

/// What a notification is about, carried by its buttons.
struct NotificationSubject {
    /// The local id of the account it came for.
    QString accountId;
    /// The post, or empty.
    QString statusId;
    /// Who wrote it ("bob@other.example") and who may read it, for a draft
    /// of an answer when the post itself cannot be read.
    QString author;
    QString visibility;
    /// The newest activity it stands for: "Mark as read" reads up to here.
    QString newestId;
    /// Where a click on it goes, for a reply that needs the thread.
    QString target;

    [[nodiscard]] QString toPayload() const;
    [[nodiscard]] static NotificationSubject fromPayload(const QString&);
};

class NotificationResponder : public QObject {
    Q_OBJECT

public:
    static constexpr auto kReply = "reply";
    static constexpr auto kLike = "favourite";
    static constexpr auto kBoost = "boost";
    static constexpr auto kRead = "read";

    /// Both repositories may be null (no store); then nothing can be sent.
    NotificationResponder(store::AccountRepository*, store::DraftRepository*,
                          QNetworkAccessManager*, QObject* parent = nullptr);

    /// The buttons: a mention can be answered, liked and boosted (a post
    /// only its people can read cannot be boosted); everything else can only
    /// be marked as read.
    [[nodiscard]] static QList<platform::NotificationAction> actionsFor(bool mention,
                                                                        const models::Status*);
    /// Every set actionsFor() can answer, for NotificationService::prepare.
    [[nodiscard]] static QList<QList<platform::NotificationAction>> actionSets();

    /// What is posted for a reply typed into a notification: the people the
    /// post names in front, without the reader and without anyone typed
    /// already; never more public than the post or than the account's own
    /// choice; behind the same content warning.
    [[nodiscard]] static QJsonObject replyPayload(const QString& typed, const models::Status&,
                                                  const QString& viewerServerId,
                                                  const QString& defaultVisibility);

    void respond(const QString& actionId, const NotificationSubject&, const QString& text);

Q_SIGNALS:
    /// Reply was pressed where nothing could be typed: the thread it is.
    void openRequested(const QString& target);
    /// The account's copy of a post changed (liked, boosted).
    void statusChanged(const QString& accountId, const aloha::models::Status&);
    void replied(const QString& accountId, const QString& parentId);
    /// Read up to `newestId`, on the server.
    void markedRead(const QString& accountId, const QString& newestId);
    /// It did not work: a title and the words to show under it.
    void failed(const aloha::ui::NotificationSubject&, const QString& title, const QString& body);

private:
    void act(network::ApiClient*, const QString& actionId, const NotificationSubject&);
    void reply(network::ApiClient*, const NotificationSubject&, const QString& typed,
               const QString& viewerServerId);
    void giveBack(const NotificationSubject&, const QJsonObject& payload, const QString& key);

    store::AccountRepository* accounts_ = nullptr;
    store::DraftRepository* drafts_ = nullptr;
    QNetworkAccessManager* network_ = nullptr;
};

}  // namespace aloha::ui
