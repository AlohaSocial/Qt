// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §10 — "Find a server with free accounts": the Aloha Directory's open
// servers, and one of them in full. The directory says who runs a server and
// where; the contact address, today's rules and whether it still takes
// people come from the server itself.

#include "aloha/network/ServerDirectory.h"
#include "aloha/network/ServerProbe.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

namespace aloha::ui {

class ServerFinder : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /// The directory could not be read, and no list is kept from earlier.
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    /// {domain, name, description, facts} each, in the order to show them.
    Q_PROPERTY(QVariantList servers READ servers NOTIFY changed)
    /// The one looked at: name, domain, about, rows ({label, value, link}
    /// each), rules and closed. Empty while none is.
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)

public:
    ServerFinder(QNetworkAccessManager*, const QString& file, QObject* parent = nullptr);

    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool failed() const { return failed_; }
    [[nodiscard]] QVariantList servers() const;
    [[nodiscard]] QVariantMap current() const;

    /// The page of the directory itself.
    Q_INVOKABLE [[nodiscard]] static QString website();
    Q_INVOKABLE void load();
    /// Shows one of the servers, and asks it for what the list cannot know.
    Q_INVOKABLE void show(const QString& domain);
    Q_INVOKABLE void showList();

    [[nodiscard]] network::ServerDirectory* directory() { return directory_; }   // tests

    /// A country's name for the person: in their language where it is spoken
    /// there, in English otherwise.
    [[nodiscard]] static QString countryName(const QString& code);

Q_SIGNALS:
    void changed();
    void currentChanged();

private:
    enum class Live { Asking, Silent, Answered };

    network::ServerDirectory* directory_;
    network::ServerProbe* probe_;
    QList<network::DirectoryServer> offered_;
    bool loading_ = false;
    bool failed_ = false;

    std::optional<network::DirectoryServer> shown_;
    Live live_ = Live::Asking;
    models::Instance instance_;
    /// A late answer of a server no longer looked at is dropped.
    int asked_ = 0;
};

}  // namespace aloha::ui
