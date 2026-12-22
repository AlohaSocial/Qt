// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Batch 11 — one request to the account's server, for a page that only
// reads and writes a few fields (Nextcloud Social's own switches, its
// statistics, the year in review). QML holds the call and hears
// finished(ok, data, error); the call deletes itself afterwards.

#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QString>
#include <QVariant>

#include <expected>
#include <functional>

namespace aloha::ui {

class ApiCall : public QObject {
    Q_OBJECT
    /// The HTTP status of the answer; 0 before it, and when none came.
    Q_PROPERTY(int status READ status CONSTANT)
    /// The route takes the Nextcloud login, and none is connected.
    Q_PROPERTY(bool needsNextcloud READ needsNextcloud CONSTANT)
    /// The server's name for why it refused, where it has one.
    Q_PROPERTY(QString code READ code CONSTANT)
public:
    /// Gives a page the answer in the shape it draws.
    using Shape = std::function<QVariant(const QVariant&)>;

    ApiCall(network::ApiClient* client, const QString& method, const QString& path,
            const QVariant& body, QObject* parent,
            network::Endpoint::Auth auth = network::Endpoint::Auth::Token);
    ApiCall(network::ApiClient* client, const network::Endpoint& endpoint, QObject* parent,
            Shape shape = {});
    /// The answer goes into `file` as it is, bytes and all: an archive, a
    /// table. `data` is then the file's path.
    ApiCall(network::ApiClient* client, const network::Endpoint& endpoint, const QString& file,
            QObject* parent);

    /// A request that takes a while to put together, such as one with a large
    /// file in it: `prepare` runs on another thread, and says so in words
    /// when there is nothing to send.
    using Prepare = std::function<std::expected<network::Endpoint, QString>()>;
    ApiCall(network::ApiClient* client, Prepare prepare, QObject* parent, Shape shape = {});

    [[nodiscard]] int status() const { return status_; }
    [[nodiscard]] QString code() const { return code_; }
    [[nodiscard]] bool needsNextcloud() const { return needsNextcloud_; }

    /// What went wrong, for the person: the server's own words where it gave
    /// any, otherwise a sentence of ours. Never "HTTP 500: ".
    [[nodiscard]] static QString readable(const network::ApiError& error,
                                          const network::Endpoint& endpoint = {});
    /// An answer that is neither JSON nor text stays bytes: read as text, an
    /// archive would come out broken.
    [[nodiscard]] static QVariant read(const QByteArray& body);

Q_SIGNALS:
    /// `data` is the answer's JSON (object or array) as a QVariant; for a
    /// text answer, the text; for any other, a QByteArray.
    void finished(bool ok, const QVariant& data, const QString& error);

private:
    void start(network::ApiClient* client, const network::Endpoint& endpoint);
    void finish(bool ok, const QVariant& data, const QString& error);

    Shape shape_;
    QString file_;
    int status_ = 0;
    QString code_;
    bool needsNextcloud_ = false;
    bool starting_ = true;
};

}  // namespace aloha::ui
