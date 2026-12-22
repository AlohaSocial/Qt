// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Batch 11 — one request to the account's server, for a page that only
// reads and writes a few fields (Nextcloud Social's own switches, its
// statistics, the year in review). QML holds the call and hears
// finished(ok, data, error); the call deletes itself afterwards.

#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QVariant>

namespace aloha::ui {

class ApiCall : public QObject {
    Q_OBJECT
public:
    ApiCall(network::ApiClient* client, const QString& method, const QString& path,
            const QVariant& body, QObject* parent,
            network::Endpoint::Auth auth = network::Endpoint::Auth::Token);

Q_SIGNALS:
    /// `data` is the answer's JSON (object or array) as a QVariant; for a
    /// non-JSON answer, the text.
    void finished(bool ok, const QVariant& data, const QString& error);
};

}  // namespace aloha::ui
