// SPDX-License-Identifier: MIT
#pragma once

// 05 §10 — Settings, and the two places this app has to be honest in public:
//
//  - **Sync.** Nextcloud Social publishes no streaming API and no Web Push,
//    deliberately. The settings screen says which one this account is getting
//    and how often, rather than showing a live indicator that never lights.
//  - **Privacy.** 10 §5's statement is load-bearing and is shown verbatim.
//    It lives here as a string so a change to it is a change to this file and
//    shows up in a diff.

#include "aloha/models/ServerCapabilities.h"
#include "aloha/network/StreamingClient.h"

#include <QObject>

namespace aloha::design {
class DesignTokens;
}

namespace aloha::intelligence {
class ServerTranslationService;
}

namespace aloha::ui {

class SettingsController : public QObject {
    Q_OBJECT

    // Appearance. 05 §3.
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY appearanceChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion
                   NOTIFY appearanceChanged)
    Q_PROPERTY(QString colourScheme READ colourScheme WRITE setColourScheme
                   NOTIFY appearanceChanged)
    /// What the scheme resolves to now: the chosen one, or the system's
    /// while "Follow the system" is chosen. Written through to the design
    /// tokens, which is what every colour in the app reads.
    Q_PROPERTY(bool dark READ dark NOTIFY appearanceChanged)

    // Reading. 05 §4, 06 §9.
    Q_PROPERTY(bool alwaysExpandContentWarnings READ alwaysExpandContentWarnings
                   WRITE setAlwaysExpandContentWarnings NOTIFY readingChanged)
    Q_PROPERTY(bool alwaysShowSensitiveMedia READ alwaysShowSensitiveMedia
                   WRITE setAlwaysShowSensitiveMedia NOTIFY readingChanged)
    Q_PROPERTY(bool autoplayVideo READ autoplayVideo WRITE setAutoplayVideo
                   NOTIFY readingChanged)
    Q_PROPERTY(bool confirmBeforeBoosting READ confirmBeforeBoosting
                   WRITE setConfirmBeforeBoosting NOTIFY readingChanged)

    // Sync. 08 §2 — the honest one.
    Q_PROPERTY(bool streamingAvailable READ streamingAvailable NOTIFY syncChanged)
    Q_PROPERTY(QString syncSummary READ syncSummary NOTIFY syncChanged)
    Q_PROPERTY(int pollIntervalSeconds READ pollIntervalSeconds
                   WRITE setPollIntervalSeconds NOTIFY syncChanged)
    Q_PROPERTY(bool desktopNotifications READ desktopNotifications
                   WRITE setDesktopNotifications NOTIFY syncChanged)

    // Translation. 10 §2, §3.
    Q_PROPERTY(bool translationAvailable READ translationAvailable NOTIFY translationChanged)
    Q_PROPERTY(bool translationEnabled READ translationEnabled
                   WRITE setTranslationEnabled NOTIFY translationChanged)

    // Server. 05 §10.
    Q_PROPERTY(QString serverSoftware READ serverSoftware NOTIFY serverChanged)
    Q_PROPERTY(QString apiBase READ apiBase NOTIFY serverChanged)
    Q_PROPERTY(QVariantList capabilityRows READ capabilityRows NOTIFY serverChanged)

    Q_PROPERTY(QString privacyStatement READ privacyStatement CONSTANT)

public:
    explicit SettingsController(design::DesignTokens* tokens, QObject* parent = nullptr);

    void setCapabilities(const models::ServerCapabilities&);
    void setStreamingClient(network::StreamingClient*);
    void setTranslationService(intelligence::ServerTranslationService*);
    /// Scoped per account: a translation preference is per account by 10 §2,
    /// and a poll interval chosen for a busy server should not follow the
    /// person to a quiet one.
    void setAccountId(const QString&);

    [[nodiscard]] double textScale() const;
    void setTextScale(double);
    [[nodiscard]] bool reduceMotion() const { return reduceMotion_; }
    void setReduceMotion(bool);
    /// system · light · dark
    [[nodiscard]] QString colourScheme() const { return colourScheme_; }
    void setColourScheme(const QString&);
    [[nodiscard]] bool dark() const { return dark_; }
    /// The system's scheme, as QStyleHints reports it. Connected to
    /// QStyleHints::colorSchemeChanged, so a system switch while the app is
    /// open is followed; tests call it directly.
    void setSystemColourScheme(Qt::ColorScheme);

    [[nodiscard]] bool alwaysExpandContentWarnings() const { return expandCWs_; }
    void setAlwaysExpandContentWarnings(bool);
    [[nodiscard]] bool alwaysShowSensitiveMedia() const { return showSensitive_; }
    void setAlwaysShowSensitiveMedia(bool);
    [[nodiscard]] bool autoplayVideo() const { return autoplay_; }
    void setAutoplayVideo(bool);
    [[nodiscard]] bool confirmBeforeBoosting() const { return confirmBoost_; }
    void setConfirmBeforeBoosting(bool);

    [[nodiscard]] bool streamingAvailable() const;
    /// The one sentence that tells the truth about how this account updates.
    [[nodiscard]] QString syncSummary() const;
    [[nodiscard]] int pollIntervalSeconds() const { return pollInterval_; }
    void setPollIntervalSeconds(int);
    [[nodiscard]] bool desktopNotifications() const { return desktopNotifications_; }
    void setDesktopNotifications(bool);

    [[nodiscard]] bool translationAvailable() const;
    [[nodiscard]] bool translationEnabled() const { return translationEnabled_; }
    void setTranslationEnabled(bool);

    [[nodiscard]] QString serverSoftware() const;
    [[nodiscard]] QString apiBase() const { return capabilities_.apiBase.toString(); }
    /// Every capability the probe settled, as {name, present, note}. 02 §3's
    /// governing rule is visible here: a person can see exactly which
    /// features their server does and does not have.
    [[nodiscard]] QVariantList capabilityRows() const;

    [[nodiscard]] QString privacyStatement() const;

    /// The poll intervals offered, in seconds.
    Q_INVOKABLE [[nodiscard]] static QList<int> pollIntervalChoices();

Q_SIGNALS:
    void appearanceChanged();
    void readingChanged();
    void syncChanged();
    void translationChanged();
    void serverChanged();

private:
    void load();
    void applyColourScheme();
    void store(const QString& key, const QVariant& value) const;
    [[nodiscard]] QString scopedKey(const QString& key) const;

    design::DesignTokens* tokens_ = nullptr;
    network::StreamingClient* streaming_ = nullptr;
    intelligence::ServerTranslationService* translation_ = nullptr;
    models::ServerCapabilities capabilities_;
    QString accountId_;
    QString colourScheme_ = QStringLiteral("system");
    Qt::ColorScheme systemScheme_ = Qt::ColorScheme::Unknown;
    bool dark_ = false;
    int  pollInterval_ = 90;
    bool reduceMotion_ = false;
    bool expandCWs_ = false;
    bool showSensitive_ = false;
    bool autoplay_ = true;
    bool confirmBoost_ = false;
    bool desktopNotifications_ = true;
    bool translationEnabled_ = false;
};

}  // namespace aloha::ui
