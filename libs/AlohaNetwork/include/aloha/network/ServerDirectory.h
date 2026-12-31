// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §10 — the Aloha Directory's list of servers, for somebody who has no
// account yet. What is trusted is the signature, never where the list came
// from: a root key pinned here signs keys.json, and a key named there signs
// servers.json (docs/lists.md of the aloha-directory repository).

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QUrl>

#include <expected>
#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;
class QRandomGenerator;

namespace aloha::network {

/// One server of the list. What the directory leaves out is empty.
struct DirectoryServer {
    QString domain;
    QString name;
    QString description;
    QString longDescription;
    QStringList languages;
    /// Country codes: where the server stands, and where who runs it sits.
    QString hostingCountry;
    QString operatorCountry;
    QString operatorName;
    QUrl operatorWebsite;
    int moderators = 0;
    int responseHours = 0;
    QUrl termsUrl;
    QUrl privacyUrl;
    QStringList rules;
    int minimumAge = 0;
    int storageMegabytes = 0;
    bool approval = false;
    bool emailRequired = false;
    /// Works with Bluesky. An entry that does not say so does not.
    bool bluesky = false;
    QString signupState;
    QString capacity;
    QString state;
    double weight = 1.0;
    double balance = 1.0;

    /// Whether a newcomer can get a free account there.
    [[nodiscard]] bool isOpen() const;
    /// Whether `language` ("de") is one of its languages.
    [[nodiscard]] bool speaks(const QString& language) const;
};

struct ServerList {
    qint64 serial = 0;
    QDateTime issuedAt;
    QList<DirectoryServer> servers;

    /// The servers with free accounts in the order to show them: those that
    /// speak `language` first, featured ones before the rest, and by chance
    /// within that, so that newcomers spread over the servers. The chance
    /// follows the directory's weights and favours servers in `country`.
    [[nodiscard]] QList<DirectoryServer> offer(const QString& language, const QString& country,
                                               QRandomGenerator&) const;
};

class ServerDirectory : public QObject {
    Q_OBJECT

public:
    /// Key id to public key.
    using Keys = QHash<QString, QByteArray>;
    struct KeySet {
        qint64 serial = 0;
        Keys keys;
    };

    static constexpr auto kWebsite = "https://directory.aloha.social/";

    /// `file` keeps the signed lists between runs; empty keeps nothing.
    ServerDirectory(QNetworkAccessManager*, const QString& file, QObject* parent = nullptr);

    /// Asks for the newest list: `ready` or `failed` follows. Offline, the
    /// kept list is used until it is 90 days old.
    void refresh();

    /// The active keys of a signed key set, or nothing when `roots` did not
    /// sign it. One issued after `now` is refused unless it is `kept`: accepted
    /// earlier.
    [[nodiscard]] static std::optional<KeySet> readKeys(const QByteArray& envelope, const Keys& roots,
                                                        const QDateTime& now, bool kept = false);
    /// A signed server list, or nothing when `keys` did not sign it.
    [[nodiscard]] static std::optional<ServerList> readServers(const QByteArray& envelope,
                                                               const Keys& keys, const QDateTime& now,
                                                               bool kept = false);

    void setSource(const QUrl& base, const Keys& roots)   // tests
    {
        base_ = base;
        roots_ = roots;
    }
    void setClock(std::function<QDateTime()> clock) { clock_ = std::move(clock); }

Q_SIGNALS:
    void ready(const aloha::network::ServerList&);
    void failed();

private:
    void load();
    void save() const;
    /// nullopt: not reached. An empty body: not changed since `tag`.
    using Answer = std::function<void(std::optional<QByteArray> body, const QByteArray& tag)>;
    void get(const QString& name, const QByteArray& tag, Answer then);
    void takeKeys(const std::optional<QByteArray>& body, const QByteArray& tag);
    void takeServers(const std::optional<QByteArray>& body, const QByteArray& tag);

    QNetworkAccessManager* nam_;
    QString file_;
    QUrl base_;
    Keys roots_;
    std::function<QDateTime()> clock_;
    bool busy_ = false;
    bool loaded_ = false;

    // The lists as they were signed. They are checked again on every use, so
    // a list whose key has been revoked since is dropped.
    QByteArray keysEnvelope_;
    QByteArray keysTag_;
    QByteArray serversEnvelope_;
    QByteArray serversTag_;
    std::optional<KeySet> keys_;
};

}  // namespace aloha::network
