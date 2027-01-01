// SPDX-License-Identifier: GPL-3.0-or-later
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
    /// 05 §2 — wear the desktop's colours and accent (on by default where the
    /// platform has a look of its own), or Aloha's own palette.
    Q_PROPERTY(bool systemColours READ systemColours WRITE setSystemColours
                   NOTIFY appearanceChanged)
    /// G81 — the theme over the scheme: standard, warm, highContrast, dim,
    /// black. Density of the timeline, serif body text, and whether like,
    /// boost and reply counts show ("Show the numbers").
    Q_PROPERTY(QString themeVariant READ themeVariant WRITE setThemeVariant NOTIFY appearanceChanged)
    Q_PROPERTY(QString density READ density WRITE setDensity NOTIFY appearanceChanged)
    Q_PROPERTY(bool serifBody READ serifBody WRITE setSerifBody NOTIFY appearanceChanged)
    Q_PROPERTY(bool showCounts READ showCounts WRITE setShowCounts NOTIFY appearanceChanged)
    /// G113 — how wide the reading column may grow: narrow, medium, wide.
    Q_PROPERTY(QString readingWidth READ readingWidth WRITE setReadingWidth NOTIFY appearanceChanged)
    /// G10 — open on the mode, post and place left at the last run.
    Q_PROPERTY(bool restorePlace READ restorePlace WRITE setRestorePlace NOTIFY appearanceChanged)
    /// G42 — a tick on like and boost, a note when a post goes out.
    Q_PROPERTY(bool playSounds READ playSounds WRITE setPlaySounds NOTIFY appearanceChanged)
    /// G113 — the Activities column and the Trends column.
    Q_PROPERTY(bool showColumns READ showColumns WRITE setShowColumns NOTIFY appearanceChanged)
    Q_PROPERTY(bool showTrends READ showTrends WRITE setShowTrends NOTIFY appearanceChanged)

    // Reading. 05 §4, 06 §9.
    Q_PROPERTY(bool alwaysExpandContentWarnings READ alwaysExpandContentWarnings
                   WRITE setAlwaysExpandContentWarnings NOTIFY readingChanged)
    Q_PROPERTY(bool alwaysShowSensitiveMedia READ alwaysShowSensitiveMedia
                   WRITE setAlwaysShowSensitiveMedia NOTIFY readingChanged)
    Q_PROPERTY(bool autoplayVideo READ autoplayVideo WRITE setAutoplayVideo
                   NOTIFY readingChanged)
    // G82 — posting defaults, per account.
    Q_PROPERTY(QString defaultVisibility READ defaultVisibility WRITE setDefaultVisibility
                   NOTIFY postingChanged)
    Q_PROPERTY(QString defaultLanguage READ defaultLanguage WRITE setDefaultLanguage
                   NOTIFY postingChanged)
    Q_PROPERTY(bool defaultSensitive READ defaultSensitive WRITE setDefaultSensitive
                   NOTIFY postingChanged)
    Q_PROPERTY(bool warnMissingDescriptions READ warnMissingDescriptions
                   WRITE setWarnMissingDescriptions NOTIFY postingChanged)
    Q_PROPERTY(bool askBeforePosting READ askBeforePosting WRITE setAskBeforePosting
                   NOTIFY postingChanged)
    Q_PROPERTY(bool startMuted READ startMuted WRITE setStartMuted NOTIFY readingChanged)
    /// G21 — the next short starts when one ends (off: shorts loop).
    Q_PROPERTY(bool autoAdvanceShorts READ autoAdvanceShorts WRITE setAutoAdvanceShorts
                   NOTIFY readingChanged)
    Q_PROPERTY(bool confirmBeforeBoosting READ confirmBeforeBoosting
                   WRITE setConfirmBeforeBoosting NOTIFY readingChanged)

    // Feeds. G16, G14, G83 — per account.
    Q_PROPERTY(bool showBoosts READ showBoosts WRITE setShowBoosts NOTIFY feedsChanged)
    /// G26 — feeds pinned beside My Feed, per account: [{kind: list | tag |
    /// bookmarks | favourites, title, id, any, all, none, local}].
    Q_PROPERTY(QVariantList pinnedFeeds READ pinnedFeeds WRITE setPinnedFeeds NOTIFY feedsChanged)
    Q_PROPERTY(bool showReplies READ showReplies WRITE setShowReplies NOTIFY feedsChanged)
    /// G14 — new posts wait behind "N new posts" while the reader is not at
    /// the top. Off, they join the timeline as they arrive, above what is
    /// being read, which stays where it is.
    Q_PROPERTY(bool holdNewPosts READ holdNewPosts WRITE setHoldNewPosts NOTIFY feedsChanged)
    /// G83 — the feeds offered here, [{key, name, description, enabled}],
    /// in sidebar order. News only where the server can narrow to it.
    Q_PROPERTY(QVariantList feedChoices READ feedChoices NOTIFY feedsChanged)
    /// The keys of the feeds the sidebar shows: home, photos, video,
    /// shorts, news.
    Q_PROPERTY(QStringList enabledFeeds READ enabledFeeds NOTIFY feedsChanged)

    // Sync. 08 §2 — the honest one.
    Q_PROPERTY(bool streamingAvailable READ streamingAvailable NOTIFY syncChanged)
    Q_PROPERTY(QString syncSummary READ syncSummary NOTIFY syncChanged)
    Q_PROPERTY(int pollIntervalSeconds READ pollIntervalSeconds
                   WRITE setPollIntervalSeconds NOTIFY syncChanged)
    Q_PROPERTY(bool desktopNotifications READ desktopNotifications
                   WRITE setDesktopNotifications NOTIFY syncChanged)

    // Notifications. G65, 08 §5 — the kinds per account; quiet hours are the
    // person's, whichever account is signed in.
    /// [{key, name, enabled}] in the order Settings shows them.
    Q_PROPERTY(QVariantList notificationKinds READ notificationKinds
                   NOTIFY notificationsChanged)
    /// The rest waits for these hours of the day; mentions never wait.
    Q_PROPERTY(bool notificationDigest READ notificationDigest WRITE setNotificationDigest
                   NOTIFY notificationsChanged)
    Q_PROPERTY(QList<int> digestHours READ digestHours NOTIFY notificationsChanged)
    /// Likes, boosts and follows at most one notification an hour.
    Q_PROPERTY(bool hourlyBundles READ hourlyBundles WRITE setHourlyBundles
                   NOTIFY notificationsChanged)
    Q_PROPERTY(bool quietHours READ quietHours WRITE setQuietHours
                   NOTIFY notificationsChanged)
    /// Whole hours, 0–23, local time. The window may wrap midnight.
    Q_PROPERTY(int quietFrom READ quietFrom WRITE setQuietFrom NOTIFY notificationsChanged)
    Q_PROPERTY(int quietTo READ quietTo WRITE setQuietTo NOTIFY notificationsChanged)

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
    [[nodiscard]] QString themeVariant() const { return variant_; }
    void setThemeVariant(const QString&);
    [[nodiscard]] QString density() const { return density_; }
    void setDensity(const QString&);
    [[nodiscard]] bool serifBody() const { return serif_; }
    void setSerifBody(bool);
    [[nodiscard]] bool showCounts() const { return showCounts_ && !focusHidesCounts_; }
    [[nodiscard]] bool showCountsPreference() const { return showCounts_; }
    /// The person's choice as their server has it: nobody edited it here.
    void adoptShowCounts(bool show);
    /// Focus lies over the numbers and the boosts and changes neither choice;
    /// making one of them while it is on lifts it off that one.
    void setFocus(bool on);
    void setShowCounts(bool);
    [[nodiscard]] QString readingWidth() const { return readingWidth_; }
    [[nodiscard]] bool restorePlace() const { return restorePlace_; }
    /// G10 — the account's place: "mode", "thread", "anchor".
    Q_INVOKABLE [[nodiscard]] QVariant place(const QString& key) const;
    Q_INVOKABLE void setPlace(const QString& key, const QVariant& value);
    void setRestorePlace(bool);
    [[nodiscard]] bool playSounds() const { return playSounds_; }
    void setPlaySounds(bool);
    [[nodiscard]] bool showColumns() const { return showColumns_; }
    void setShowColumns(bool);
    [[nodiscard]] bool showTrends() const { return showTrends_; }
    void setShowTrends(bool);
    void setReadingWidth(const QString&);
    void setColourScheme(const QString&);
    [[nodiscard]] bool dark() const { return dark_; }
    [[nodiscard]] bool systemColours() const { return systemColours_; }
    void setSystemColours(bool);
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
    [[nodiscard]] QString defaultVisibility() const { return defaultVisibility_; }
    /// The same for an account that is not the one shown.
    [[nodiscard]] static QString storedDefaultVisibility(const QString& accountId);
    void setDefaultVisibility(const QString&);
    [[nodiscard]] QString defaultLanguage() const { return defaultLanguage_; }
    void setDefaultLanguage(const QString&);
    [[nodiscard]] bool defaultSensitive() const { return defaultSensitive_; }
    void setDefaultSensitive(bool);
    [[nodiscard]] bool warnMissingDescriptions() const { return warnMissingAlt_; }
    void setWarnMissingDescriptions(bool);
    [[nodiscard]] bool askBeforePosting() const { return askBeforePosting_; }
    void setAskBeforePosting(bool);
    [[nodiscard]] bool startMuted() const { return startMuted_; }
    void setStartMuted(bool);
    [[nodiscard]] bool autoAdvanceShorts() const { return autoAdvance_; }
    void setAutoAdvanceShorts(bool);
    /// G82 — the server's own posting preferences (GET /api/v1/preferences)
    /// are the defaults until the person chooses here.
    void adoptServerPreferences(const QString& visibility, const QString& language, bool sensitive);
    void setConfirmBeforeBoosting(bool);

    [[nodiscard]] bool showBoosts() const { return showBoosts_ && !focusHidesBoosts_; }
    [[nodiscard]] QVariantList pinnedFeeds() const;
    void setPinnedFeeds(const QVariantList& feeds);
    void setShowBoosts(bool);
    [[nodiscard]] bool showReplies() const { return showReplies_; }
    void setShowReplies(bool);
    [[nodiscard]] bool holdNewPosts() const { return holdNewPosts_; }
    void setHoldNewPosts(bool);
    [[nodiscard]] QVariantList feedChoices() const;
    [[nodiscard]] QStringList enabledFeeds() const;
    /// Turning off the last feed left is refused: there would be nothing
    /// to show. Returns whether the change was made.
    Q_INVOKABLE bool setFeedEnabled(const QString& key, bool enabled);
    Q_INVOKABLE [[nodiscard]] bool feedEnabled(const QString& key) const;
    /// G12 — the timeline source last chosen for a feed ("home" for My
    /// Feed, or a mode's key): "home", "local" or "federated", or empty.
    [[nodiscard]] QString feedSource(const QString& feed) const;
    void setFeedSource(const QString& feed, const QString& source);

    [[nodiscard]] bool streamingAvailable() const;
    /// The one sentence that tells the truth about how this account updates.
    [[nodiscard]] QString syncSummary() const;
    [[nodiscard]] int pollIntervalSeconds() const { return pollInterval_; }
    void setPollIntervalSeconds(int);
    [[nodiscard]] bool desktopNotifications() const { return desktopNotifications_; }
    void setDesktopNotifications(bool);

    [[nodiscard]] QVariantList notificationKinds() const;
    /// The keys of the kinds raised: mentions, follows, likes, boosts,
    /// polls, posts, edits, server.
    [[nodiscard]] QStringList enabledNotificationKinds() const { return notificationKinds_; }
    Q_INVOKABLE void setNotificationKindEnabled(const QString& key, bool enabled);
    [[nodiscard]] static QStringList notificationKindKeys();
    [[nodiscard]] bool notificationDigest() const { return notificationDigest_; }
    void setNotificationDigest(bool);
    [[nodiscard]] QList<int> digestHours() const { return digestHours_; }
    Q_INVOKABLE void setDigestHour(int index, int hour);
    /// Up to four, never fewer than one.
    Q_INVOKABLE void addDigestHour();
    Q_INVOKABLE void removeLastDigestHour();
    [[nodiscard]] bool hourlyBundles() const { return hourlyBundles_; }
    void setHourlyBundles(bool);
    [[nodiscard]] bool quietHours() const { return quietHours_; }
    void setQuietHours(bool);
    [[nodiscard]] int quietFrom() const { return quietFrom_; }
    void setQuietFrom(int);
    [[nodiscard]] int quietTo() const { return quietTo_; }
    void setQuietTo(int);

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
    /// The person changed "Show the numbers" here: the session syncs it to
    /// a Nextcloud server (G81 [NC]).
    void showCountsEdited(bool show);
    void postingChanged();
    void appearanceChanged();
    void readingChanged();
    void syncChanged();
    void translationChanged();
    void serverChanged();
    void feedsChanged();
    void notificationsChanged();

private:
    void load();
    void applyColourScheme();
    void store(const QString& key, const QVariant& value) const;
    void storeDigestHours();
    [[nodiscard]] QString scopedKey(const QString& key) const;
    [[nodiscard]] QString countsKey() const;

    design::DesignTokens* tokens_ = nullptr;
    network::StreamingClient* streaming_ = nullptr;
    intelligence::ServerTranslationService* translation_ = nullptr;
    models::ServerCapabilities capabilities_;
    QString accountId_;
    QString colourScheme_ = QStringLiteral("system");
    QString variant_ = QStringLiteral("standard");
    QString density_ = QStringLiteral("comfortable");
    bool serif_ = false;
    /// Off until the reader asks for them, as on the server and in the
    /// other apps.
    bool showCounts_ = false;
    bool focusHidesCounts_ = false;
    bool focusHidesBoosts_ = false;
    QString readingWidth_ = QStringLiteral("medium");
    bool restorePlace_ = true;
    bool playSounds_ = false;
    bool showColumns_ = false;
    bool showTrends_ = false;
    Qt::ColorScheme systemScheme_ = Qt::ColorScheme::Unknown;
    bool dark_ = false;
    bool systemColours_ = true;
    QString defaultVisibility_ = QStringLiteral("public");
    QString defaultLanguage_;
    bool defaultSensitive_ = false;
    bool warnMissingAlt_ = true;
    bool askBeforePosting_ = false;
    bool startMuted_ = true;
    bool autoAdvance_ = false;
    /// Set while this class overrides the style hints' scheme, so the
    /// change it causes is not mistaken for the desktop's.
    bool applyingScheme_ = false;
    Qt::ColorScheme styleOverride_ = Qt::ColorScheme::Unknown;
    int  pollInterval_ = 90;
    bool reduceMotion_ = false;
    bool expandCWs_ = false;
    bool showSensitive_ = false;
    bool autoplay_ = true;
    bool confirmBoost_ = false;
    bool desktopNotifications_ = true;
    QStringList notificationKinds_;
    bool notificationDigest_ = false;
    QList<int> digestHours_{8};
    bool hourlyBundles_ = false;
    bool quietHours_ = false;
    int quietFrom_ = 22;
    int quietTo_ = 7;
    bool translationEnabled_ = false;
    bool showBoosts_ = true;
    bool showReplies_ = true;
    bool holdNewPosts_ = true;
    /// Stored as chosen; a feed the server cannot source reads as off.
    QStringList chosenFeeds_;
};

}  // namespace aloha::ui
