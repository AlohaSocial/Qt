// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SettingsController.h"

#include "aloha/ui/NotificationDelivery.h"
#include "aloha/ui/SyncScheduler.h"

#include <QJsonArray>
#include <QJsonDocument>

#include "aloha/design/DesignTokens.h"
#include "aloha/intelligence/ServerTranslationService.h"
#include "aloha/intelligence/TranslationService.h"

#include <algorithm>

#include <QGuiApplication>
#include <QHash>
#include <QLocale>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QVariantMap>

namespace aloha::ui {

SettingsController::SettingsController(design::DesignTokens* tokens, QObject* parent)
    : QObject(parent), tokens_(tokens)
{
    // Only a GUI application has style hints; a console test does not.
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        QStyleHints* hints = QGuiApplication::styleHints();
        systemScheme_ = hints->colorScheme();
        connect(hints, &QStyleHints::colorSchemeChanged, this,
                &SettingsController::setSystemColourScheme);
    }
    load();
    applyColourScheme();
}

void SettingsController::setSystemColourScheme(Qt::ColorScheme scheme)
{
    if (applyingScheme_) {
        return;
    }
    systemScheme_ = scheme;
    applyColourScheme();
}

void SettingsController::setSystemColours(bool use)
{
    if (systemColours_ == use) {
        return;
    }
    systemColours_ = use;
    QSettings().setValue(QStringLiteral("appearance/systemColours"), use);
    if (tokens_ != nullptr) {
        tokens_->setUseSystemColours(use);
    }
    Q_EMIT appearanceChanged();
}

void SettingsController::applyColourScheme()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // The control style (Fluent, KDE's, the app's own) draws light or dark
    // from the style hints, not from the tokens. A scheme chosen in the app
    // is pushed there, so a dark app on a light desktop gets dark controls;
    // "system" hands the decision back to the desktop.
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        QStyleHints* hints = app->styleHints();
        const Qt::ColorScheme wanted =
            colourScheme_ == QLatin1String("dark")    ? Qt::ColorScheme::Dark
            : colourScheme_ == QLatin1String("light") ? Qt::ColorScheme::Light
                                                      : Qt::ColorScheme::Unknown;
        if (wanted != styleOverride_) {
            applyingScheme_ = true;
            hints->setColorScheme(wanted);
            applyingScheme_ = false;
            // Handing the decision back: what the desktop says now is the
            // system's scheme, not the override that stood until a moment ago.
            if (wanted == Qt::ColorScheme::Unknown) {
                systemScheme_ = hints->colorScheme();
            }
            styleOverride_ = wanted;
        }
    }
#endif
    bool dark = false;
    if (colourScheme_ == QLatin1String("dark")) {
        dark = true;
    } else if (colourScheme_ == QLatin1String("system")) {
        if (systemScheme_ == Qt::ColorScheme::Unknown) {
            // A platform that does not report a scheme still has a palette;
            // a dark window colour means a dark desktop.
            const auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
            dark = app != nullptr
                && QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
        } else {
            dark = systemScheme_ == Qt::ColorScheme::Dark;
        }
    }
    if (tokens_ != nullptr) {
        tokens_->setDark(dark);
    }
    if (dark_ != dark) {
        dark_ = dark;
        Q_EMIT appearanceChanged();
    }
}

QString SettingsController::storedDefaultVisibility(const QString& accountId)
{
    return QSettings()
        .value(QStringLiteral("accounts/%1/defaultVisibility").arg(accountId),
               QStringLiteral("public"))
        .toString();
}

QString SettingsController::scopedKey(const QString& key) const
{
    // Appearance is the person's and follows them between accounts; reading,
    // sync and translation are the account's. The caller picks by passing a
    // key with or without a leading "account/".
    if (!key.startsWith(QLatin1String("account/"))) {
        return key;
    }
    return QStringLiteral("accounts/%1/%2")
        .arg(accountId_.isEmpty() ? QStringLiteral("default") : accountId_,
             key.mid(QStringLiteral("account/").size()));
}

QString SettingsController::countsKey() const
{
    // Nextcloud stores this per user; a cached choice for one signed-in
    // account must never become another account's preference. Other servers
    // retain the device-wide appearance preference.
    return capabilities_.isNextcloudSocial() && !accountId_.isEmpty()
           && accountId_ != QLatin1String("local-public")
        ? scopedKey(QStringLiteral("account/showCounts"))
        : QStringLiteral("appearance/showCounts");
}

void SettingsController::store(const QString& key, const QVariant& value) const
{
    QSettings().setValue(scopedKey(key), value);
}

void SettingsController::load()
{
    QSettings settings;
    colourScheme_ = settings.value(QStringLiteral("appearance/colourScheme"),
                                   QStringLiteral("system")).toString();
    systemColours_ = settings.value(QStringLiteral("appearance/systemColours"), true).toBool();
    variant_ = settings.value(QStringLiteral("appearance/variant"), QStringLiteral("standard")).toString();
    density_ = settings.value(QStringLiteral("appearance/density"), QStringLiteral("comfortable")).toString();
    serif_ = settings.value(QStringLiteral("appearance/serif"), false).toBool();
    showCounts_ = settings.value(countsKey(), false).toBool();
    readingWidth_ = settings.value(QStringLiteral("appearance/readingWidth"), QStringLiteral("medium")).toString();
    restorePlace_ = settings.value(QStringLiteral("appearance/restorePlace"), true).toBool();
    playSounds_ = settings.value(QStringLiteral("appearance/playSounds"), false).toBool();
    showColumns_ = settings.value(QStringLiteral("appearance/showColumns"), false).toBool();
    showTrends_ = settings.value(QStringLiteral("appearance/showTrends"), false).toBool();
    if (tokens_ != nullptr) {
        tokens_->setVariantName(variant_);
    }
    if (tokens_ != nullptr) {
        tokens_->setUseSystemColours(systemColours_);
    }
    reduceMotion_ = settings.value(QStringLiteral("appearance/reduceMotion"), false)
                        .toBool();

    expandCWs_ = settings.value(scopedKey(QStringLiteral("account/expandCWs")), false)
                     .toBool();
    showSensitive_ =
        settings.value(scopedKey(QStringLiteral("account/showSensitive")), false)
            .toBool();
    defaultVisibility_ = settings.value(scopedKey(QStringLiteral("account/defaultVisibility")),
                                        QStringLiteral("public")).toString();
    defaultLanguage_ = settings.value(scopedKey(QStringLiteral("account/defaultLanguage")),
                                      QLocale().name().left(2)).toString();
    defaultSensitive_ = settings.value(scopedKey(QStringLiteral("account/defaultSensitive")), false).toBool();
    warnMissingAlt_ = settings.value(scopedKey(QStringLiteral("account/warnMissingAlt")), true).toBool();
    askBeforePosting_ = settings.value(scopedKey(QStringLiteral("account/askBeforePosting")), false).toBool();
    startMuted_ = settings.value(scopedKey(QStringLiteral("account/startMuted")), true).toBool();
    autoAdvance_ = settings.value(QStringLiteral("media/autoAdvanceShorts"), false).toBool();
    autoplay_ = settings.value(scopedKey(QStringLiteral("account/autoplay")), true)
                    .toBool();
    confirmBoost_ =
        settings.value(scopedKey(QStringLiteral("account/confirmBoost")), false).toBool();
    pollInterval_ =
        settings.value(scopedKey(QStringLiteral("account/pollInterval")), 90).toInt();
    desktopNotifications_ =
        settings.value(scopedKey(QStringLiteral("account/desktopNotifications")), true)
            .toBool();
    notificationKinds_ = settings
                             .value(scopedKey(QStringLiteral("account/notificationKinds")),
                                    notificationKindKeys())
                             .toStringList();
    notificationDigest_ =
        settings.value(scopedKey(QStringLiteral("account/notificationDigest")), false).toBool();
    hourlyBundles_ =
        settings.value(scopedKey(QStringLiteral("account/hourlyBundles")), false).toBool();
    digestHours_.clear();
    for (const QString& hour :
         settings.value(scopedKey(QStringLiteral("account/digestHours"))).toStringList()) {
        bool ok = false;
        const int h = hour.toInt(&ok);
        if (ok && h >= 0 && h <= 23 && digestHours_.size() < NotificationDelivery::kMaxDigestHours) {
            digestHours_.append(h);
        }
    }
    if (digestHours_.isEmpty()) {
        digestHours_ = {8};
    }
    // Quiet hours are the person's, not the account's: Android's choice, and
    // a night is a night whichever account is signed in.
    quietHours_ = settings.value(QStringLiteral("notifications/quietHours"), false).toBool();
    quietFrom_ = std::clamp(settings.value(QStringLiteral("notifications/quietFrom"), 22).toInt(),
                            0, 23);
    quietTo_ = std::clamp(settings.value(QStringLiteral("notifications/quietTo"), 7).toInt(),
                          0, 23);
    // 10 §2 — off until switched on, per account. The default is false and
    // stays false on a server that cannot translate anyway.
    translationEnabled_ =
        settings.value(scopedKey(QStringLiteral("account/translation")), false).toBool();

    showBoosts_ = settings.value(scopedKey(QStringLiteral("account/showBoosts")), true).toBool();
    showReplies_ =
        settings.value(scopedKey(QStringLiteral("account/showReplies")), true).toBool();
    holdNewPosts_ =
        settings.value(scopedKey(QStringLiteral("account/holdNewPosts")), true).toBool();
    // G83 — My Feed, Photos, Videos and Shorts to begin with, as Apple
    // offers them; News joins when switched on, as on Android.
    chosenFeeds_ = settings
                       .value(scopedKey(QStringLiteral("account/feeds")),
                              QStringList{QStringLiteral("home"), QStringLiteral("photos"),
                                          QStringLiteral("video"), QStringLiteral("shorts")})
                       .toStringList();

    if (translation_ != nullptr) {
        translation_->setEnabled(translationEnabled_ && translationAvailable());
    }
}

void SettingsController::setAccountId(const QString& id)
{
    if (accountId_ == id) {
        return;
    }
    const bool shown = showCounts();
    accountId_ = id;
    load();
    if (shown != showCounts()) Q_EMIT appearanceChanged();
    Q_EMIT readingChanged();
    Q_EMIT syncChanged();
    Q_EMIT translationChanged();
    Q_EMIT feedsChanged();
    Q_EMIT notificationsChanged();
}

void SettingsController::setCapabilities(const models::ServerCapabilities& caps)
{
    const QString previousCountsKey = countsKey();
    capabilities_ = caps;
    if (previousCountsKey != countsKey()) {
        showCounts_ = QSettings().value(countsKey(), false).toBool();
        Q_EMIT appearanceChanged();
    }
    if (translation_ != nullptr) {
        translation_->setCapabilities(caps);
        // 10 §3 — availability is the administrator's decision, so a stored
        // "on" against a server with no provider stays stored but inert.
        translation_->setEnabled(translationEnabled_ && translationAvailable());
    }
    Q_EMIT serverChanged();
    Q_EMIT syncChanged();
    Q_EMIT translationChanged();
    Q_EMIT feedsChanged();
}

void SettingsController::setStreamingClient(network::StreamingClient* client)
{
    streaming_ = client;
    if (streaming_ != nullptr) {
        connect(streaming_, &network::StreamingClient::stateChanged, this,
                &SettingsController::syncChanged);
    }
    Q_EMIT syncChanged();
}

void SettingsController::setTranslationService(
    intelligence::ServerTranslationService* service)
{
    translation_ = service;
    if (translation_ != nullptr) {
        translation_->setCapabilities(capabilities_);
        translation_->setEnabled(translationEnabled_ && translationAvailable());
    }
    Q_EMIT translationChanged();
}

// ---- Appearance -----------------------------------------------------------

double SettingsController::textScale() const
{
    return tokens_ != nullptr ? tokens_->textScale() : 1.0;
}

void SettingsController::setTextScale(double scale)
{
    if (tokens_ == nullptr) {
        return;
    }
    tokens_->setTextScale(scale);
    Q_EMIT appearanceChanged();
}

void SettingsController::setReduceMotion(bool value)
{
    if (reduceMotion_ == value) {
        return;
    }
    reduceMotion_ = value;
    QSettings().setValue(QStringLiteral("appearance/reduceMotion"), value);
    Q_EMIT appearanceChanged();
}

void SettingsController::setColourScheme(const QString& scheme)
{
    if (scheme != QLatin1String("system") && scheme != QLatin1String("light")
        && scheme != QLatin1String("dark")) {
        return;
    }
    if (colourScheme_ == scheme) {
        return;
    }
    colourScheme_ = scheme;
    QSettings().setValue(QStringLiteral("appearance/colourScheme"), scheme);
    applyColourScheme();
    Q_EMIT appearanceChanged();
}

void SettingsController::setThemeVariant(const QString& variant)
{
    static const QStringList known{QStringLiteral("standard"), QStringLiteral("warm"),
                                   QStringLiteral("highContrast"), QStringLiteral("dim"),
                                   QStringLiteral("black")};
    if (!known.contains(variant) || variant == variant_) {
        return;
    }
    variant_ = variant;
    QSettings().setValue(QStringLiteral("appearance/variant"), variant);
    if (tokens_ != nullptr) {
        tokens_->setVariantName(variant);
    }
    Q_EMIT appearanceChanged();
}

void SettingsController::setDensity(const QString& density)
{
    if ((density != QLatin1String("compact") && density != QLatin1String("comfortable")
         && density != QLatin1String("spacious")) || density == density_) {
        return;
    }
    density_ = density;
    QSettings().setValue(QStringLiteral("appearance/density"), density);
    Q_EMIT appearanceChanged();
}

void SettingsController::setSerifBody(bool serif)
{
    if (serif == serif_) {
        return;
    }
    serif_ = serif;
    QSettings().setValue(QStringLiteral("appearance/serif"), serif);
    Q_EMIT appearanceChanged();
}

void SettingsController::setShowCounts(bool show)
{
    if (show == showCounts()) {
        return;
    }
    focusHidesCounts_ = false;
    const bool edited = show != showCounts_;
    showCounts_ = show;
    // A Nextcloud choice is persisted when the server confirms it. The
    // session stores any pending intent separately, so a failed save cannot
    // replace the last known value on disk.
    if (countsKey() == QLatin1String("appearance/showCounts")) {
        QSettings().setValue(countsKey(), show);
    }
    Q_EMIT appearanceChanged();
    if (edited) {
        Q_EMIT showCountsEdited(show);
    }
}

void SettingsController::adoptShowCounts(bool show)
{
    QSettings().setValue(countsKey(), show);
    if (show == showCounts_) return;
    showCounts_ = show;
    Q_EMIT appearanceChanged();
}

void SettingsController::setFocus(bool on)
{
    focusHidesCounts_ = on;
    focusHidesBoosts_ = on;
    Q_EMIT appearanceChanged();
    Q_EMIT feedsChanged();
}

void SettingsController::setReadingWidth(const QString& width)
{
    if ((width != QLatin1String("narrow") && width != QLatin1String("medium")
         && width != QLatin1String("wide")) || width == readingWidth_) {
        return;
    }
    readingWidth_ = width;
    QSettings().setValue(QStringLiteral("appearance/readingWidth"), width);
    Q_EMIT appearanceChanged();
}

QVariant SettingsController::place(const QString& key) const
{
    return QSettings().value(scopedKey(QStringLiteral("account/place/") + key));
}

void SettingsController::setPlace(const QString& key, const QVariant& value)
{
    store(QStringLiteral("account/place/") + key, value);
}

void SettingsController::setShowColumns(bool on)
{
    if (on == showColumns_) {
        return;
    }
    showColumns_ = on;
    QSettings().setValue(QStringLiteral("appearance/showColumns"), on);
    Q_EMIT appearanceChanged();
}

void SettingsController::setShowTrends(bool on)
{
    if (on == showTrends_) {
        return;
    }
    showTrends_ = on;
    QSettings().setValue(QStringLiteral("appearance/showTrends"), on);
    Q_EMIT appearanceChanged();
}

void SettingsController::setPlaySounds(bool on)
{
    if (on == playSounds_) {
        return;
    }
    playSounds_ = on;
    QSettings().setValue(QStringLiteral("appearance/playSounds"), on);
    Q_EMIT appearanceChanged();
}

void SettingsController::setRestorePlace(bool restore)
{
    if (restore == restorePlace_) {
        return;
    }
    restorePlace_ = restore;
    QSettings().setValue(QStringLiteral("appearance/restorePlace"), restore);
    Q_EMIT appearanceChanged();
}

// ---- Reading --------------------------------------------------------------

void SettingsController::setAlwaysExpandContentWarnings(bool value)
{
    if (expandCWs_ == value) {
        return;
    }
    expandCWs_ = value;
    store(QStringLiteral("account/expandCWs"), value);
    Q_EMIT readingChanged();
}

void SettingsController::setAlwaysShowSensitiveMedia(bool value)
{
    if (showSensitive_ == value) {
        return;
    }
    showSensitive_ = value;
    store(QStringLiteral("account/showSensitive"), value);
    Q_EMIT readingChanged();
}

void SettingsController::setAutoplayVideo(bool value)
{
    if (autoplay_ == value) {
        return;
    }
    autoplay_ = value;
    store(QStringLiteral("account/autoplay"), value);
    Q_EMIT readingChanged();
}

void SettingsController::setDefaultVisibility(const QString& value)
{
    static const QStringList allowed{QStringLiteral("public"), QStringLiteral("unlisted"),
                                     QStringLiteral("private"), QStringLiteral("direct")};
    if (!allowed.contains(value) || defaultVisibility_ == value) {
        return;
    }
    defaultVisibility_ = value;
    store(QStringLiteral("account/defaultVisibility"), value);
    Q_EMIT postingChanged();
}

void SettingsController::setDefaultLanguage(const QString& value)
{
    if (defaultLanguage_ == value) {
        return;
    }
    defaultLanguage_ = value;
    store(QStringLiteral("account/defaultLanguage"), value);
    Q_EMIT postingChanged();
}

void SettingsController::setDefaultSensitive(bool value)
{
    if (defaultSensitive_ == value) {
        return;
    }
    defaultSensitive_ = value;
    store(QStringLiteral("account/defaultSensitive"), value);
    Q_EMIT postingChanged();
}

void SettingsController::setWarnMissingDescriptions(bool value)
{
    if (warnMissingAlt_ == value) {
        return;
    }
    warnMissingAlt_ = value;
    store(QStringLiteral("account/warnMissingAlt"), value);
    Q_EMIT postingChanged();
}

void SettingsController::setAskBeforePosting(bool value)
{
    if (askBeforePosting_ == value) {
        return;
    }
    askBeforePosting_ = value;
    store(QStringLiteral("account/askBeforePosting"), value);
    Q_EMIT postingChanged();
}

void SettingsController::setStartMuted(bool value)
{
    if (startMuted_ == value) {
        return;
    }
    startMuted_ = value;
    store(QStringLiteral("account/startMuted"), value);
    Q_EMIT readingChanged();
}

void SettingsController::setAutoAdvanceShorts(bool value)
{
    if (autoAdvance_ == value) {
        return;
    }
    autoAdvance_ = value;
    QSettings().setValue(QStringLiteral("media/autoAdvanceShorts"), value);
    Q_EMIT readingChanged();
}

void SettingsController::adoptServerPreferences(const QString& visibility, const QString& language,
                                                bool sensitive)
{
    QSettings settings;
    // Only what the person has not chosen here.
    if (!settings.contains(scopedKey(QStringLiteral("account/defaultVisibility")))
        && !visibility.isEmpty()) {
        defaultVisibility_ = visibility;
    }
    if (!settings.contains(scopedKey(QStringLiteral("account/defaultLanguage")))
        && !language.isEmpty()) {
        defaultLanguage_ = language;
    }
    if (!settings.contains(scopedKey(QStringLiteral("account/defaultSensitive")))) {
        defaultSensitive_ = sensitive;
    }
    Q_EMIT postingChanged();
}

void SettingsController::setConfirmBeforeBoosting(bool value)
{
    if (confirmBoost_ == value) {
        return;
    }
    confirmBoost_ = value;
    store(QStringLiteral("account/confirmBoost"), value);
    Q_EMIT readingChanged();
}

// ---- Feeds. G16, G14, G83. ------------------------------------------------

QVariantList SettingsController::pinnedFeeds() const
{
    return QJsonDocument::fromJson(QSettings().value(scopedKey(QStringLiteral("account/pinnedFeeds")))
                                       .toByteArray())
        .array()
        .toVariantList();
}

void SettingsController::setPinnedFeeds(const QVariantList& feeds)
{
    store(QStringLiteral("account/pinnedFeeds"),
          QJsonDocument(QJsonArray::fromVariantList(feeds)).toJson(QJsonDocument::Compact));
    Q_EMIT feedsChanged();
}

void SettingsController::setShowBoosts(bool value)
{
    if (showBoosts() == value) {
        return;
    }
    focusHidesBoosts_ = false;
    showBoosts_ = value;
    store(QStringLiteral("account/showBoosts"), value);
    Q_EMIT feedsChanged();
}

void SettingsController::setShowReplies(bool value)
{
    if (showReplies_ == value) {
        return;
    }
    showReplies_ = value;
    store(QStringLiteral("account/showReplies"), value);
    Q_EMIT feedsChanged();
}

void SettingsController::setHoldNewPosts(bool value)
{
    if (holdNewPosts_ == value) {
        return;
    }
    holdNewPosts_ = value;
    store(QStringLiteral("account/holdNewPosts"), value);
    Q_EMIT feedsChanged();
}

namespace {

struct FeedInfo {
    const char* key;
    const char* name;
    const char* description;
};

// In sidebar order. G22 — Audio plays in the window's mini player.
constexpr FeedInfo kFeeds[] = {
    {"home",   QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "My Feed"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Everything, in order")},
    {"photos", QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Photos"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "A grid of photos")},
    {"video",  QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Videos"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Posts with video")},
    {"shorts", QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Shorts"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Short vertical clips, full screen")},
    {"audio",  QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Audio"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Podcasts, music and voice notes")},
    {"news",   QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "News"),
     QT_TRANSLATE_NOOP("aloha::ui::SettingsController", "Posts that share an article")},
};

}  // namespace

QVariantList SettingsController::feedChoices() const
{
    QVariantList out;
    for (const FeedInfo& f : kFeeds) {
        const QString key = QString::fromLatin1(f.key);
        // 06 §9 rule 3 — what the server cannot source is not offered.
        if (key == QLatin1String("news") && !capabilities_.onlyNewsFilter) {
            continue;
        }
        out.append(QVariantMap{{QStringLiteral("key"), key},
                               {QStringLiteral("name"), tr(f.name)},
                               {QStringLiteral("description"), tr(f.description)},
                               {QStringLiteral("enabled"), feedEnabled(key)}});
    }
    return out;
}

bool SettingsController::feedEnabled(const QString& key) const
{
    return enabledFeeds().contains(key);
}

QStringList SettingsController::enabledFeeds() const
{
    QStringList out;
    for (const FeedInfo& f : kFeeds) {
        const QString key = QString::fromLatin1(f.key);
        if (key == QLatin1String("news") && !capabilities_.onlyNewsFilter) {
            continue;
        }
        if (chosenFeeds_.contains(key)) {
            out.append(key);
        }
    }
    // Only News was left on, and this server cannot source it: My Feed
    // stands in rather than an empty sidebar.
    if (out.isEmpty()) {
        out.append(QStringLiteral("home"));
    }
    return out;
}

bool SettingsController::setFeedEnabled(const QString& key, bool enabled)
{
    if (feedEnabled(key) == enabled) {
        return true;
    }
    if (!enabled && enabledFeeds().size() <= 1) {
        return false;   // the last one stays: there would be nothing to read
    }
    if (enabled) {
        chosenFeeds_.append(key);
    } else {
        chosenFeeds_.removeAll(key);
    }
    store(QStringLiteral("account/feeds"), chosenFeeds_);
    Q_EMIT feedsChanged();
    return true;
}

QString SettingsController::feedSource(const QString& feed) const
{
    return QSettings().value(scopedKey(QStringLiteral("account/source/") + feed)).toString();
}

void SettingsController::setFeedSource(const QString& feed, const QString& source)
{
    store(QStringLiteral("account/source/") + feed, source);
}

// ---- Sync. 08 §2. ---------------------------------------------------------

QList<int> SettingsController::pollIntervalChoices() { return {30, 60, 90, 180, 300}; }

bool SettingsController::streamingAvailable() const
{
    return capabilities_.streamingUrl.has_value()
        && !capabilities_.streamingUrl->isEmpty();
}

QString SettingsController::syncSummary() const
{
    if (!streamingAvailable()) {
        // The honest sentence. Nextcloud Social returns an empty `urls`
        // object precisely so a client can say this rather than spin.
        return tr("This server does not offer live updates, so Aloha checks "
                  "for new posts every %n second(s). It also has no push "
                  "notifications, so nothing arrives while the app is closed.",
                  nullptr, pollInterval_);
    }
    if (streaming_ != nullptr && streaming_->connected()) {
        return tr("Connected for live updates. Aloha also checks every %n "
                  "second(s) in case the connection drops.", nullptr,
                  qMax(pollInterval_, SyncScheduler::kStreamingInterval));
    }
    return tr("This server offers live updates, but the connection is not up "
              "right now. Checking every %n second(s) instead.", nullptr,
              pollInterval_);
}

void SettingsController::setPollIntervalSeconds(int seconds)
{
    // Clamped to the offered set rather than accepting anything: a 5-second
    // poll is how an account gets rate-limited off its own server.
    const QList<int> choices = pollIntervalChoices();
    const int chosen = choices.contains(seconds) ? seconds : 90;
    if (pollInterval_ == chosen) {
        return;
    }
    pollInterval_ = chosen;
    store(QStringLiteral("account/pollInterval"), chosen);
    Q_EMIT syncChanged();
}

void SettingsController::setDesktopNotifications(bool value)
{
    if (desktopNotifications_ == value) {
        return;
    }
    desktopNotifications_ = value;
    store(QStringLiteral("account/desktopNotifications"), value);
    Q_EMIT syncChanged();
    Q_EMIT notificationsChanged();
}

// ---- Notifications. G65, 08 §5. --------------------------------------------

QStringList SettingsController::notificationKindKeys()
{
    return {QStringLiteral("mentions"), QStringLiteral("follows"), QStringLiteral("likes"),
            QStringLiteral("boosts"),   QStringLiteral("polls"),   QStringLiteral("posts"),
            QStringLiteral("edits"),    QStringLiteral("server")};
}

QVariantList SettingsController::notificationKinds() const
{
    // Android's channels, in the web app's words.
    const QHash<QString, QString> names{
        {QStringLiteral("mentions"), tr("Mentions and replies")},
        {QStringLiteral("follows"),  tr("Follows and follow requests")},
        {QStringLiteral("likes"),    tr("Favorites")},
        {QStringLiteral("boosts"),   tr("Boosts")},
        {QStringLiteral("polls"),    tr("Polls")},
        {QStringLiteral("posts"),    tr("New posts")},
        {QStringLiteral("edits"),    tr("Edits")},
        {QStringLiteral("server"),   tr("Notices from your server")},
    };
    QVariantList out;
    for (const QString& key : notificationKindKeys()) {
        out.append(QVariantMap{{QStringLiteral("key"), key},
                               {QStringLiteral("name"), names.value(key)},
                               {QStringLiteral("enabled"), notificationKinds_.contains(key)}});
    }
    return out;
}

void SettingsController::setNotificationKindEnabled(const QString& key, bool enabled)
{
    if (!notificationKindKeys().contains(key) || notificationKinds_.contains(key) == enabled) {
        return;
    }
    if (enabled) {
        notificationKinds_.append(key);
    } else {
        notificationKinds_.removeAll(key);
    }
    store(QStringLiteral("account/notificationKinds"), notificationKinds_);
    Q_EMIT notificationsChanged();
}

void SettingsController::setNotificationDigest(bool value)
{
    if (notificationDigest_ == value) {
        return;
    }
    notificationDigest_ = value;
    store(QStringLiteral("account/notificationDigest"), value);
    Q_EMIT notificationsChanged();
}

void SettingsController::setHourlyBundles(bool value)
{
    if (hourlyBundles_ == value) {
        return;
    }
    hourlyBundles_ = value;
    store(QStringLiteral("account/hourlyBundles"), value);
    Q_EMIT notificationsChanged();
}

void SettingsController::storeDigestHours()
{
    QStringList hours;
    for (const int hour : std::as_const(digestHours_)) {
        hours.append(QString::number(hour));
    }
    store(QStringLiteral("account/digestHours"), hours);
    Q_EMIT notificationsChanged();
}

void SettingsController::setDigestHour(int index, int hour)
{
    hour = std::clamp(hour, 0, 23);
    if (index < 0 || index >= digestHours_.size() || digestHours_.at(index) == hour) {
        return;
    }
    digestHours_[index] = hour;
    storeDigestHours();
}

void SettingsController::addDigestHour()
{
    if (digestHours_.size() < NotificationDelivery::kMaxDigestHours) {
        digestHours_.append(std::min(23, digestHours_.last() + 2));
        storeDigestHours();
    }
}

void SettingsController::removeLastDigestHour()
{
    if (digestHours_.size() > 1) {
        digestHours_.removeLast();
        storeDigestHours();
    }
}

void SettingsController::setQuietHours(bool value)
{
    if (quietHours_ == value) {
        return;
    }
    quietHours_ = value;
    QSettings().setValue(QStringLiteral("notifications/quietHours"), value);
    Q_EMIT notificationsChanged();
}

void SettingsController::setQuietFrom(int hour)
{
    hour = std::clamp(hour, 0, 23);
    if (quietFrom_ == hour) {
        return;
    }
    quietFrom_ = hour;
    QSettings().setValue(QStringLiteral("notifications/quietFrom"), hour);
    Q_EMIT notificationsChanged();
}

void SettingsController::setQuietTo(int hour)
{
    hour = std::clamp(hour, 0, 23);
    if (quietTo_ == hour) {
        return;
    }
    quietTo_ = hour;
    QSettings().setValue(QStringLiteral("notifications/quietTo"), hour);
    Q_EMIT notificationsChanged();
}

// ---- Translation. 10 §2, §3. ----------------------------------------------

bool SettingsController::translationAvailable() const
{
    return intelligence::TranslationService::isAvailable(capabilities_);
}

void SettingsController::setTranslationEnabled(bool value)
{
    if (translationEnabled_ == value) {
        return;
    }
    translationEnabled_ = value;
    store(QStringLiteral("account/translation"), value);
    if (translation_ != nullptr) {
        translation_->setEnabled(value && translationAvailable());
    }
    Q_EMIT translationChanged();
}

// ---- Server ---------------------------------------------------------------

QString SettingsController::serverSoftware() const
{
    if (capabilities_.softwareName.isEmpty()) {
        return tr("Unknown");
    }
    return capabilities_.softwareVersion.isEmpty()
               ? capabilities_.softwareName
               : QStringLiteral("%1 %2").arg(capabilities_.softwareName,
                                             capabilities_.softwareVersion);
}

QVariantList SettingsController::capabilityRows() const
{
    auto row = [](const QString& name, bool present, const QString& note = {}) {
        return QVariantMap{{QStringLiteral("name"), name},
                           {QStringLiteral("present"), present},
                           {QStringLiteral("note"), note}};
    };

    QVariantList rows;
    rows.append(row(tr("Live updates (streaming)"), streamingAvailable(),
                    streamingAvailable()
                        ? QString()
                        : tr("Not offered by this server — Aloha polls instead.")));
    rows.append(row(tr("Push notifications"),
                    capabilities_.webPushVapidKey.has_value(),
                    capabilities_.webPushVapidKey.has_value()
                        ? tr("Advertised, but this desktop app does not "
                             "register for it — see docs/08 §6.")
                        : tr("Not offered by this server.")));
    rows.append(row(tr("Grouped notifications"), capabilities_.groupedNotifications));
    rows.append(row(tr("Notification policy"), capabilities_.notificationPolicy));
    rows.append(row(tr("Filters (v2)"), capabilities_.filtersV2));
    rows.append(row(tr("Edit history"), capabilities_.editHistory));
    rows.append(row(tr("Translation"), capabilities_.translation,
                    capabilities_.translation && capabilities_.translationLanguages.isEmpty()
                        ? tr("Advertised, but no language pairs were offered.")
                        : QString()));
    rows.append(row(tr("Photos mode"), capabilities_.onlyMediaFilter));
    rows.append(row(tr("Video mode"), capabilities_.onlyVideoFilter));
    rows.append(row(tr("News mode"), capabilities_.onlyNewsFilter));
    rows.append(row(tr("Adaptive video (HLS)"), capabilities_.hlsLadder));
    rows.append(row(tr("Resume where you left off"), capabilities_.watchPositions));
    rows.append(row(tr("24-hour shorts"), capabilities_.stories));
    rows.append(row(tr("Collections"), capabilities_.collections));
    rows.append(row(tr("Emoji reactions"), capabilities_.emojiReactions));
    rows.append(row(tr("Quote posts"), capabilities_.quotePosts));
    rows.append(row(tr("Attach from Nextcloud Files"),
                    capabilities_.mediaFromNextcloudFiles));
    return rows;
}

QString SettingsController::privacyStatement() const
{
    // 10 §5, verbatim. This string is load-bearing: any change that would
    // make it false requires docs/10 §5 to change first, in the same commit.
    return tr(
        "Aloha Social has no AI features that run on this computer, and sends "
        "nothing to any AI service. Your posts, drafts, images and threads are "
        "not sent to Aloha Social, to Nextcloud, to Anthropic, to OpenAI, or to "
        "any other company.\n\n"
        "The one exception is Translate. When you press it, that post's text "
        "goes to your own server's translation provider — the one your server's "
        "administrator chose — and nowhere else.\n\n"
        "If you connect your Nextcloud and switch on its Assistant, Rewrite, "
        "Describe and Summarize do the same: when you press one, that text or "
        "picture goes to your own Nextcloud's Assistant — the AI provider its "
        "administrator chose — and nowhere else. Nothing else you write is ever "
        "sent anywhere except to the server you posted it to.")
        + QStringLiteral("\n\n")
        + tr("If you downloaded Aloha Social from its releases page, it asks "
             "GitHub once a day whether there is a newer version. It sends the "
             "version you have and nothing about you, and you can switch it off "
             "in Settings → About.");
}

}  // namespace aloha::ui
