// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G06, 03 §10 — the sign-in screen's four states: empty, probing, found
// (the server's card, its rules, "Sign in") and failed (what was tried,
// "Try again", "Copy server setup instructions", Advanced → API address).
// G04 — the same flow adds a second account, or signs an expired one in
// again, without touching the account that is showing until it succeeds:
// it has its own client, probe and OAuth flow.

#include "aloha/models/Account.h"
#include "aloha/models/Instance.h"
#include "aloha/models/ServerCapabilities.h"
#include "aloha/network/ApiClient.h"
#include "aloha/network/OAuthFlow.h"
#include "aloha/network/ServerProbe.h"

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

/// What a successful sign-in hands the session.
struct SignInResult {
    QString token;
    models::Account account;
    QUrl apiBase;
    models::ServerCapabilities capabilities;
    /// {id, text, hint} for the report sheet.
    QVariantList rules;
    QString serverTitle;
    /// The app registration the token was issued to: a server revokes a
    /// token only for that one.
    network::ClientRegistration registration;
};

class SignInController : public QObject {
    Q_OBJECT

    Q_PROPERTY(Phase phase READ phase NOTIFY changed)
    /// "first" (nothing signed in yet), "add" (Add account…) or "again"
    /// (an expired sign-in).
    Q_PROPERTY(QString purpose READ purpose NOTIFY changed)
    /// For "again": whose sign-in this renews.
    Q_PROPERTY(QString againHandle READ againHandle NOTIFY changed)
    /// The address being tried right now, while probing.
    Q_PROPERTY(QString candidate READ candidate NOTIFY changed)

    // The server's card, once found.
    Q_PROPERTY(QString serverTitle READ serverTitle NOTIFY changed)
    Q_PROPERTY(QString serverDomain READ serverDomain NOTIFY changed)
    Q_PROPERTY(QString serverDescription READ serverDescription NOTIFY changed)
    Q_PROPERTY(QString thumbnailUrl READ thumbnailUrl NOTIFY changed)
    /// "1,234 people · Registrations open" — what the card says under the
    /// name.
    Q_PROPERTY(QString serverFacts READ serverFacts NOTIFY changed)
    /// [{id, text, hint}].
    Q_PROPERTY(QVariantList rules READ rules NOTIFY changed)
    /// The server itself: Nextcloud Social cannot create an account through
    /// the client API, so this is only ever a way out to the server.
    Q_PROPERTY(QString createAccountUrl READ createAccountUrl NOTIFY changed)
    /// "Found at Nextcloud Social, without the rewrite rules." when it was
    /// not the domain root; empty otherwise.
    Q_PROPERTY(QString foundAt READ foundAt NOTIFY changed)
    Q_PROPERTY(QString apiBase READ apiBase NOTIFY changed)

    // A failure.
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY changed)
    Q_PROPERTY(QStringList attempted READ attempted NOTIFY changed)
    Q_PROPERTY(bool offersServerSnippet READ offersServerSnippet NOTIFY changed)

public:
    enum class Phase { Idle, Probing, Found, Authorising, Failed };
    Q_ENUM(Phase)

    explicit SignInController(QNetworkAccessManager* network = nullptr,
                              QObject* parent = nullptr);

    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] QString purpose() const { return purpose_; }
    [[nodiscard]] QString againHandle() const { return againHandle_; }
    [[nodiscard]] QString candidate() const { return candidate_; }
    [[nodiscard]] QString serverTitle() const;
    [[nodiscard]] QString serverDomain() const { return instance_.domain; }
    [[nodiscard]] QString serverDescription() const;
    [[nodiscard]] QString thumbnailUrl() const;
    [[nodiscard]] QString serverFacts() const;
    [[nodiscard]] QVariantList rules() const { return rules_; }
    [[nodiscard]] QString createAccountUrl() const;
    [[nodiscard]] QString foundAt() const { return foundAt_; }
    [[nodiscard]] QString apiBase() const { return apiBase_.toString(); }
    [[nodiscard]] QString errorMessage() const { return error_; }
    [[nodiscard]] QStringList attempted() const { return attempted_; }
    [[nodiscard]] bool offersServerSnippet() const { return offersSnippet_; }
    /// The capabilities settled for the server found, for reading it
    /// without signing in.
    [[nodiscard]] models::ServerCapabilities capabilities() const { return capabilities_; }

    /// A server address or a handle: cloud.example.com, @you@cloud.example.com.
    Q_INVOKABLE [[nodiscard]] static bool isValidAddress(const QString& typed);
    /// What "Copy server setup instructions" copies: the Apache and nginx
    /// rules that serve the client API at the domain root.
    [[nodiscard]] static QString serverSnippet();
    /// The plain-language name of a candidate base: "the domain root",
    /// "Nextcloud Social, without the rewrite rules", …
    [[nodiscard]] static QString explain(const QUrl& candidate, const QString& typed);

    /// Starts over for "first" or "add".
    Q_INVOKABLE void begin(const QString& purpose);
    /// G94 — the next authorisation also asks for the admin API.
    void askForModeration(bool on);
    /// A server already known — an expired account's ("again", with its
    /// handle) or the one a guest is reading — straight to its approval
    /// page. Its own API base first: a manual one from Advanced would not
    /// be found again by discovery; discovery from the host if it moved.
    void beginAt(const QString& purpose, const QString& handle, const QUrl& apiBase);
    Q_INVOKABLE void probe(const QString& typed);
    /// Advanced → API address → Use this address.
    Q_INVOKABLE void useManualBase(const QString& base);
    /// "Sign in": the person's own browser, waiting on loopback.
    Q_INVOKABLE void authorise();
    /// "Use a different server": back to the field.
    Q_INVOKABLE void reset();
    /// Closed without signing in.
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void copyServerSnippet();

    /// For tests: where a finished OAuth flow would hand over.
    void finish(const QString& token, const models::Account& me,
                const network::ClientRegistration& registration = {});

Q_SIGNALS:
    void changed();
    void succeeded(const aloha::ui::SignInResult& result);
    void snippetCopied();

private:
    void setPhase(Phase);
    void fail(const QString& message, const QStringList& attempted, bool snippet);
    /// The server found: its card, then its capabilities.
    void adopt(const QUrl& apiBase, const models::Instance&, const QString& typed,
               bool authoriseWhenReady);

    network::ApiClient* client_ = nullptr;
    network::ServerProbe* probe_ = nullptr;
    network::OAuthFlow* oauth_ = nullptr;

    Phase phase_ = Phase::Idle;
    QString purpose_ = QStringLiteral("first");
    QString againHandle_;
    QString typed_;
    QString candidate_;
    QUrl apiBase_;
    models::Instance instance_;
    models::ServerCapabilities capabilities_;
    QVariantList rules_;
    QString foundAt_;
    QString error_;
    QStringList attempted_;
    bool offersSnippet_ = false;
    /// Bumped by every probe, reset and cancel: a late answer for an
    /// earlier attempt is dropped.
    int attempt_ = 0;
};

}  // namespace aloha::ui
