// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Bringing things into the account from elsewhere, moving here from another
// account and away to one. `session.pages.moving`;
// the routes are MigrationController's.
// Every call answers with an ApiCall, as those of ServerPages do.

#include "aloha/network/Endpoint.h"
#include "aloha/ui/ApiCall.h"

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include <functional>

namespace aloha::ui {

class ServerPages;

class AccountMoving : public QObject {
    Q_OBJECT
    /// What a file can bring: [{kind, title, filter}].
    Q_PROPERTY(QVariantList kinds READ kinds CONSTANT)

public:
    explicit AccountMoving(ServerPages* pages);

    [[nodiscard]] QVariantList kinds() const;
    [[nodiscard]] Q_INVOKABLE QString titleOf(const QString& kind) const;

    /// Sends a file to be imported. It is read away from the window, as an
    /// archive may be 100 MB; one over the server's limit is not sent.
    /// `fetchMedia` counts for "posts" only.
    Q_INVOKABLE QObject* bring(const QString& kind, const QUrl& file, bool fetchMedia);
    Q_INVOKABLE QObject* bringVideo(const QString& address, bool fetchMedia);
    /// The imports asked for, newest first, each with `title`, `active` and
    /// `lines`: what went wrong, in words.
    Q_INVOKABLE QObject* imports();
    Q_INVOKABLE QObject* dismissImport(const QString& id);

    // -- Moving here -------------------------------------------------------------------
    /// {acct, name, avatar, url, following, posts, finishable}
    Q_INVOKABLE QObject* inspect(const QString& handle);
    Q_INVOKABLE QObject* moveHere(const QString& handle, bool follows, bool posts, bool fetchMedia);
    /// Answers with the address the old server is told to move at.
    Q_INVOKABLE QObject* finishMoveHere(const QString& handle);
    Q_INVOKABLE QObject* finishStatus();

    // -- Aliases, and moving away. The Nextcloud login. --------------------------------
    Q_INVOKABLE QObject* aliases();
    Q_INVOKABLE QObject* addAlias(const QString& alias);
    Q_INVOKABLE QObject* removeAlias(const QString& alias);
    /// {movedTo, movedAt, mayMove, mayMoveAt}, the times as dates.
    Q_INVOKABLE QObject* moveStatus();
    Q_INVOKABLE QObject* moveAway(const QString& target, const QString& confirm, const QString& bluesky,
                                  const QString& password);
    Q_INVOKABLE QObject* undoMove(const QString& password);
    /// This account's whole handle as its server writes it, "alice@cloud.example".
    Q_INVOKABLE QObject* ownHandle();
    /// Whether what was typed is that handle; case and a leading @ don't matter.
    Q_INVOKABLE static bool isHandle(const QString& typed, const QString& handle);

    /// Deletes the Social account for good. The app signs out of it once the
    /// server has said so, also when another account is shown by then.
    Q_INVOKABLE QObject* deleteAccount(const QString& confirm);

    // -- People from an Instagram archive. The Nextcloud login. ------------------------
    /// The names in it to try, each {handle}.
    Q_INVOKABLE QObject* peopleIn(const QUrl& file);
    /// Looks up to 25 of them up: {checked, found: [{handle, name, url, avatar}]}.
    Q_INVOKABLE QObject* findPeople(const QStringList& handles);
    /// Follows them, as an import that the list of imports shows.
    Q_INVOKABLE QObject* follow(const QStringList& handles);

    /// Why the server refused, in the person's language where its code is
    /// known, otherwise its own sentence.
    [[nodiscard]] Q_INVOKABLE static QString reason(const QString& code, const QString& sentence);

private:
    [[nodiscard]] static QVariant shapeMoveStatus(const QVariant& answer);
    [[nodiscard]] QVariant shapeImports(const QVariant& answer) const;

    /// A call with a file in it, read on another thread.
    ApiCall* sent(const QUrl& file, qint64 limit,
                  std::function<network::Endpoint(const QByteArray&, const QString&)> request,
                  ApiCall::Shape shape = {});

    ServerPages* pages_;
};

}  // namespace aloha::ui
