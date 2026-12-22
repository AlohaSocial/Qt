// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Bringing things into the account from elsewhere. `session.pages.moving`;
// the routes are MigrationController's.
// Every call answers with an ApiCall, as those of ServerPages do.

#include "aloha/network/Endpoint.h"

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

namespace aloha::ui {

class ApiCall;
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

    /// Why the server refused, in the person's language where its code is
    /// known, otherwise its own sentence.
    [[nodiscard]] Q_INVOKABLE static QString reason(const QString& code, const QString& sentence);

private:
    [[nodiscard]] QVariant shapeImports(const QVariant& answer) const;

    ServerPages* pages_;
};

}  // namespace aloha::ui
