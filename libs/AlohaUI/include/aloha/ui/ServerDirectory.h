// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §10 — the servers of the Aloha Directory, for somebody without an
// account. The directory publishes one signed list for everybody; choosing
// from it happens on this computer.
//
// What leaves the computer: two requests to directory.aloha.social when the
// screen with the list is opened, and one to a server when it is chosen. They
// carry the app's name and version, no cookie, no language and nothing about
// the person; not even an ETag, which a server could make one of its own for
// everybody.
//
// A list whose signature does not check out is not shown, not in part either.
// The last good one is kept as it came and checked again each time it is
// used, so a key that has been revoked takes the lists it signed with it.

#include "aloha/models/DirectoryServer.h"
#include "aloha/network/SignedList.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVariantList>

#include <expected>
#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkRequest;

namespace aloha::ui {

class ServerDirectory : public QObject {
    Q_OBJECT
    /// Whether this build can check a signature. Where it cannot, there is no
    /// list and nothing is asked: the directory's website is the way.
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /// Why there is no list to show, in one sentence.
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /// What to know about the list that is shown: that it is an older one.
    Q_PROPERTY(QString note READ note NOTIFY changed)
    /// How many servers the list has, whatever the filter says.
    Q_PROPERTY(int listed READ listed NOTIFY changed)
    /// The rows, in order. See row() for what one has.
    Q_PROPERTY(QVariantList servers READ servers NOTIFY serversChanged)
    /// The filter "Works with Bluesky". Off each time the list is opened.
    Q_PROPERTY(bool blueskyOnly READ blueskyOnly WRITE setBlueskyOnly NOTIFY filterChanged)

    /// The server chosen, while it is being asked whether it still takes
    /// people, and once it has said yes.
    Q_PROPERTY(QString asking READ asking NOTIFY changed)
    Q_PROPERTY(QString confirmed READ confirmed NOTIFY changed)
    /// The confirmed server named a sign-up page that is its own.
    Q_PROPERTY(bool hasSignUpPage READ hasSignUpPage NOTIFY changed)
    /// The chosen server gave no usable answer.
    Q_PROPERTY(QString chooseError READ chooseError NOTIFY changed)
    /// The server chosen last has filled up; said over the list.
    Q_PROPERTY(QString full READ full NOTIFY changed)

public:
    static constexpr auto kWebsite = "https://directory.aloha.social/";

    /// What decides that a list is genuine. The app's own is built in; there
    /// is no setting for it, and QML cannot reach it.
    struct Trust {
        network::ListKeys rootKeys;
        const platform::SignatureVerifier* verifier = nullptr;
        std::function<QDateTime()> clock;
    };
    [[nodiscard]] static Trust builtInTrust();

    /// `network` is for tests; without one it makes its own, shared with no
    /// account.
    explicit ServerDirectory(QNetworkAccessManager* network = nullptr, QObject* parent = nullptr);

    [[nodiscard]] bool offered() const { return trust_.verifier != nullptr; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QString note() const { return note_; }
    [[nodiscard]] int listed() const { return static_cast<int>(all_.size()); }
    [[nodiscard]] QVariantList servers() const { return rows_; }
    [[nodiscard]] bool blueskyOnly() const { return blueskyOnly_; }
    void setBlueskyOnly(bool);
    [[nodiscard]] QString asking() const { return asking_; }
    [[nodiscard]] QString confirmed() const { return confirmed_; }
    [[nodiscard]] bool hasSignUpPage() const { return !signUpPage_.isEmpty(); }
    [[nodiscard]] QString chooseError() const { return chooseError_; }
    [[nodiscard]] QString full() const { return full_; }

    /// The screen with the list has come up: shows what is kept and asks for
    /// the current one.
    Q_INVOKABLE void open();
    /// "Try again".
    Q_INVOKABLE void reload();
    /// Asks the server itself whether it still takes people.
    Q_INVOKABLE void choose(const QString& domain);
    /// Back to the list, or the screen closed.
    Q_INVOKABLE void unchoose();
    /// The confirmed server's sign-up page, in the browser.
    Q_INVOKABLE void createAccount();
    Q_INVOKABLE void openTerms(const QString& domain);
    Q_INVOKABLE void openPrivacy(const QString& domain);
    Q_INVOKABLE void openWebsite();

    void setUrlOpener(std::function<void(const QUrl&)> opener) { opener_ = std::move(opener); }

    /// For tests.
    void setTrust(Trust);
    void setListAddress(const QUrl& base) { base_ = base; }
    void setLanguage(const QString& code) { language_ = code; }
    void setFolder(const QString& folder) { folder_ = folder; }

Q_SIGNALS:
    void changed();
    void serversChanged();
    void filterChanged();

private:
    enum class Failure { Unreachable, NotGenuine };
    using Answer = std::function<void(const std::optional<QByteArray>&)>;

    void refresh(bool lastTry);
    void failed(Failure);
    void fetch(QNetworkRequest, qint64 largest, const Answer&);

    /// The kept copies: read from disk once, checked on every use.
    void readKept();
    using Kept = std::expected<network::SignedList, network::ListProblem>;
    [[nodiscard]] Kept keptKeySet();
    [[nodiscard]] Kept keptServers();
    /// Checks a copy that was fetched and keeps it when it is a newer one.
    [[nodiscard]] bool keep(const QByteArray& envelope, const QString& name);
    void store(const QString& name, const QByteArray& envelope);

    /// The rows from the kept list, as far as it can be used.
    void show();
    void arrange();
    [[nodiscard]] QVariantMap row(const models::DirectoryServer&, bool suggested) const;
    [[nodiscard]] const models::DirectoryServer* server(const QString& domain) const;

    QNetworkAccessManager* network_ = nullptr;
    Trust trust_;
    std::function<void(const QUrl&)> opener_;
    QUrl base_;
    QString folder_;
    QString language_;

    bool read_ = false;
    QByteArray keys_;
    QByteArray list_;
    QElapsedTimer fetched_;

    QList<models::DirectoryServer> all_;
    QVariantList rows_;
    /// Servers that said themselves that they take nobody.
    QSet<QString> closed_;
    bool blueskyOnly_ = false;
    bool loading_ = false;
    QString error_;
    QString note_;

    QString asking_;
    QString confirmed_;
    QUrl signUpPage_;
    QString chooseError_;
    QString full_;
    /// Bumped by every choice: a late answer for an earlier one is dropped.
    int choice_ = 0;
};

}  // namespace aloha::ui
