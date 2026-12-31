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
    /// What the address field starts with: the server of a sign-in begun by
    /// beginAt(), empty for a new one.
    Q_PROPERTY(QString address READ address NOTIFY changed)
    /// From Continue until the account is there or the attempt has ended:
    /// the button says "Connecting…" and the field waits.
    Q_PROPERTY(bool working READ working NOTIFY changed)
    /// The server's own sign-in page, while the browser is out: "Copy link"
    /// for when it did not open, or opened in the wrong browser.
    Q_PROPERTY(QString approvalUrl READ approvalUrl NOTIFY changed)
    /// The browser shows the sign-up page rather than the sign-in page.
    Q_PROPERTY(bool creatingAccount READ creatingAccount NOTIFY changed)
    /// The system said it could not open a browser at all.
    Q_PROPERTY(bool browserDidNotOpen READ browserDidNotOpen NOTIFY changed)

    // The server, once found.
    Q_PROPERTY(QString serverTitle READ serverTitle NOTIFY changed)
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
    [[nodiscard]] QString address() const { return knownBase_.host(); }
    [[nodiscard]] bool working() const
    {
        return phase_ == Phase::Probing || phase_ == Phase::Found || phase_ == Phase::Authorising;
    }
    [[nodiscard]] QString approvalUrl() const { return approvalUrl_.toString(QUrl::FullyEncoded); }
    [[nodiscard]] bool browserDidNotOpen() const { return browserDidNotOpen_; }
    [[nodiscard]] bool creatingAccount() const { return creatingAccount_; }
    [[nodiscard]] QString serverTitle() const;
    /// {id, text, hint}, for the report sheet.
    [[nodiscard]] QVariantList rules() const { return rules_; }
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
    /// Starts over for "first" or "add".
    Q_INVOKABLE void begin(const QString& purpose);
    /// G94 — the next authorisation also asks for the admin API.
    void askForModeration(bool on);
    /// A server already known — an expired account's ("again", with its
    /// handle) or the one a guest is reading — straight to its approval
    /// page. Its own API base first: a manual one from Advanced would not
    /// be found again by discovery; discovery from the host if it moved.
    void beginAt(const QString& purpose, const QString& handle, const QUrl& apiBase);
    /// "Continue", the screen's one action: finds the server and goes
    /// straight on to its own sign-in page. There is no stop in between:
    /// the address was the person's whole answer.
    Q_INVOKABLE void connectTo(const QString& typed);
    /// "Read without signing in": finds the server and says readyToLook.
    Q_INVOKABLE void lookAt(const QString& typed);
    /// Advanced → API address → Use this address: continues as connectTo.
    Q_INVOKABLE void useManualBase(const QString& base);
    /// "Create an account": finds the server and opens its sign-up page,
    /// from which it comes back signed in. For a server from the directory.
    Q_INVOKABLE void createAccountAt(const QString& domain);
    /// Finds the server and stops at Found.
    void probe(const QString& typed);
    /// The person's own browser, waiting on loopback.
    void authorise(const QUrl& signupPage = {});
    /// The field is being edited after a failure, or the attempt is over:
    /// back to the field, for the same purpose.
    Q_INVOKABLE void reset();
    /// "Cancel" while waiting, or the dialog closed: back to the field with
    /// nothing to apologise for.
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void copyServerSnippet();
    Q_INVOKABLE void copyApprovalLink();

    /// For tests: where a finished OAuth flow would hand over.
    void finish(const QString& token, const models::Account& me,
                const network::ClientRegistration& registration = {});

Q_SIGNALS:
    void changed();
    void succeeded(const aloha::ui::SignInResult& result);
    /// begin() or beginAt(): the field starts over with this address.
    void started(const QString& address);
    /// lookAt() found the server.
    void readyToLook();
    void snippetCopied();

private:
    /// What finding the server leads to.
    enum class Then { Stop, Authorise, Look, CreateAccount };
    void discover(const QString& typed, Then then);
    /// The server signed in to before (or being read), by its own API base.
    void resume(Then then);
    void setPhase(Phase);
    void fail(const QString& message, const QStringList& attempted, bool snippet);
    /// The server found: its capabilities, then what comes next.
    void adopt(const QUrl& apiBase, const models::Instance&, Then then);

    network::ApiClient* client_ = nullptr;
    network::ServerProbe* probe_ = nullptr;
    network::OAuthFlow* oauth_ = nullptr;

    Phase phase_ = Phase::Idle;
    QString purpose_ = QStringLiteral("first");
    QString againHandle_;
    /// beginAt()'s server, kept for another try.
    QUrl knownBase_;
    QUrl approvalUrl_;
    bool browserDidNotOpen_ = false;
    bool creatingAccount_ = false;
    QUrl apiBase_;
    models::Instance instance_;
    models::ServerCapabilities capabilities_;
    QVariantList rules_;
    QString error_;
    QStringList attempted_;
    bool offersSnippet_ = false;
    /// Bumped by every probe, reset and cancel: a late answer for an
    /// earlier attempt is dropped.
    int attempt_ = 0;
};

}  // namespace aloha::ui
