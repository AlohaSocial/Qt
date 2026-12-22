// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 11 §7 — whether there is a newer version. At most once a day the app asks
// the GitHub releases of its own repository, and says so when there is one;
// getting it stays with the person, in the browser. Nothing is downloaded and
// nothing about the person or the computer is sent: the request carries the
// app's name and version, and no cookie.
//
// Copies that something else keeps up to date (Flatpak, a distribution's
// package) are built without it: ALOHA_UPDATE_CHECK=OFF, the default.

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace aloha::ui {

class UpdateChecker : public QObject {
    Q_OBJECT
    /// Whether this copy looks for updates at all: Settings shows the rest
    /// only then.
    Q_PROPERTY(bool offered READ offered CONSTANT)
    /// The switch in Settings → About. On until switched off.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    /// The newer version ("0.2.0"), or empty.
    Q_PROPERTY(QString available READ available NOTIFY changed)

public:
    /// `version` is the running one.
    UpdateChecker(bool offered, const QString& version, QObject* parent = nullptr);
    ~UpdateChecker() override;

    /// Starts the daily question, a little after the start.
    void start();

    [[nodiscard]] bool offered() const { return offered_; }
    [[nodiscard]] bool enabled() const { return enabled_; }
    void setEnabled(bool);
    [[nodiscard]] QString available() const { return available_; }
    /// The new version's page, in the browser.
    Q_INVOKABLE void openReleasePage() const;

    /// Asks if a day has passed since the last time. Public for the timer
    /// and the tests.
    void checkIfDue();

    /// "v0.2.0" newer than "0.1.0". A pre-release or anything that is not a
    /// plain version number is not.
    [[nodiscard]] static bool isNewer(const QString& tag, const QString& than);

    void setEndpoint(const QUrl& url) { endpoint_ = url; }        // tests
    void setClock(std::function<QDateTime()> clock) { clock_ = std::move(clock); }

Q_SIGNALS:
    void changed();
    /// Once per new version: Main.qml says it in passing.
    void found(const QString& version);

private:
    void ask();
    void read(QNetworkReply* reply);
    void offer(const QString& tag);

    bool offered_;
    bool enabled_ = true;
    QString version_;
    QString available_;
    QUrl endpoint_;
    std::function<QDateTime()> clock_;
    QNetworkAccessManager* nam_ = nullptr;
    QTimer timer_;
};

}  // namespace aloha::ui
