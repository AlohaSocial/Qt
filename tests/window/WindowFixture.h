// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 12 §2 — the app's real QML, in its real window, against MockServer. Nothing
// here reaches the person: the platform is offscreen, settings and cache are
// temporary, the credential store is in memory, no link leaves, and tray and
// notifications are stand-ins.
//
// ALOHA_LOOK picks the desktop (adwaita, breeze, fluent, mac), as in the app.
// ALOHA_WINDOW_SHOTS=<directory> writes the pictures the tests take there.

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "aloha/design/DesignTokens.h"
#include "aloha/media/BlurHashProvider.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/ActionTable.h"
#include "aloha/platform/AutostartService.h"
#include "aloha/platform/BadgeService.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/platform/MenuBar.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/platform/SystemLook.h"
#include "aloha/platform/TrayService.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/AboutInfo.h"
#include "aloha/ui/ChromeBridge.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/DesktopController.h"
#include "aloha/ui/IconProvider.h"
#include "aloha/ui/MediaActions.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/RoundImageProvider.h"
#include "aloha/ui/SampleData.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/StylePalette.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"
#include "aloha/ui/UpdateChecker.h"

namespace aloha::testing {

/// Stands in for MpvPlayer: the same properties, no sound and no picture.
class FakePlayer : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source MEMBER source_ NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool muted MEMBER muted_ NOTIFY changed)
    Q_PROPERTY(bool loop MEMBER loop_ NOTIFY changed)
    Q_PROPERTY(bool ready READ ready CONSTANT)
    Q_PROPERTY(double position MEMBER position_ NOTIFY changed)
    Q_PROPERTY(double duration MEMBER duration_ NOTIFY durationChanged)
    Q_PROPERTY(int volume MEMBER volume_ NOTIFY changed)
    Q_PROPERTY(double speed MEMBER speed_ NOTIFY changed)
    Q_PROPERTY(bool audioOnly MEMBER audioOnly_ NOTIFY changed)
    Q_PROPERTY(QVariantList tracks MEMBER tracks_ NOTIFY changed)
    Q_PROPERTY(int videoWidth MEMBER videoWidth_ NOTIFY changed)
    Q_PROPERTY(int videoHeight MEMBER videoHeight_ NOTIFY changed)
    Q_PROPERTY(bool available READ ready CONSTANT)
    Q_PROPERTY(bool localFiles MEMBER localFiles_ NOTIFY changed)
public:
    using QQuickItem::QQuickItem;
    Q_INVOKABLE void seek(double s) { position_ = s; Q_EMIT changed(); }
    Q_INVOKABLE void selectTrack(const QString&, int) {}
    Q_INVOKABLE void play() { setPlaying(true); }
    Q_INVOKABLE void pause() { setPlaying(false); }
    Q_INVOKABLE void stop() { setPlaying(false); }
    Q_INVOKABLE void togglePlay() { setPlaying(!playing_); }
    [[nodiscard]] bool playing() const { return playing_; }
    [[nodiscard]] bool ready() const { return true; }

Q_SIGNALS:
    void changed();
    void durationChanged();
    void playingChanged();
    void readyChanged();
    void finished();
    void endOfFile();
    void errorOccurred(const QString& message);

private:
    void setPlaying(bool on)
    {
        if (playing_ != on) {
            playing_ = on;
            Q_EMIT playingChanged();
        }
    }
    QUrl source_;
    bool playing_ = false, muted_ = false, loop_ = false, audioOnly_ = false, localFiles_ = false;
    double position_ = 0, duration_ = 60, speed_ = 1;
    int volume_ = 80, videoWidth_ = 1280, videoHeight_ = 720;
    QVariantList tracks_;
};

/// Every address the QML asks for: noted, and answered with nothing.
class RecordingNetwork : public QQmlNetworkAccessManagerFactory {
public:
    [[nodiscard]] QStringList asked() const
    {
        const QMutexLocker lock(&mutex_);
        return asked_;
    }
    QNetworkAccessManager* create(QObject* parent) override { return new Manager(this, parent); }

private:
    class Manager : public QNetworkAccessManager {
    public:
        Manager(RecordingNetwork* owner, QObject* parent)
            : QNetworkAccessManager(parent), owner_(owner) {}

    protected:
        QNetworkReply* createRequest(Operation op, const QNetworkRequest& request,
                                     QIODevice* data) override
        {
            {
                const QMutexLocker lock(&owner_->mutex_);
                owner_->asked_.append(request.url().toString());
            }
            QNetworkRequest nowhere(request);
            nowhere.setUrl(QUrl(QStringLiteral("data:,")));
            return QNetworkAccessManager::createRequest(op, nowhere, data);
        }

    private:
        RecordingNetwork* owner_;
    };
    mutable QMutex mutex_;
    QStringList asked_;
};

/// Notifications that go nowhere.
class SilentNotifications : public platform::NotificationService {
public:
    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] QString unavailableReason() const override { return {}; }
    void post(const platform::DesktopNotification&) override {}
    void withdraw(const QString&) override {}
};

/// The QML of the source tree laid out as the modules it is built into, once
/// per run: one directory per module with a qmldir naming its singletons.
class QmlModules {
public:
    QmlModules()
    {
        lay(QStringLiteral(ALOHA_SOURCE_DIR "/app/qml"), QStringLiteral("Aloha"));
        lay(QStringLiteral(ALOHA_SOURCE_DIR "/app/style/AlohaStyle"), QStringLiteral("AlohaStyle"));
        QDir(root_.path()).mkpath(QStringLiteral("Aloha/sounds"));
        for (const char* sound : {"tick.wav", "sent.wav"}) {
            QFile::copy(QStringLiteral(ALOHA_SOURCE_DIR "/app/sounds/") + QLatin1String(sound),
                        root_.filePath(QStringLiteral("Aloha/sounds/") + QLatin1String(sound)));
        }
    }
    [[nodiscard]] QString importPath() const { return root_.path(); }
    [[nodiscard]] QUrl url(const QString& file) const
    {
        return QUrl::fromLocalFile(root_.filePath(QStringLiteral("Aloha/") + file));
    }

private:
    void lay(const QString& from, const QString& module)
    {
        const QDir source(from);
        QDir(root_.path()).mkpath(module);
        QByteArray qmldir = "module " + module.toUtf8() + "\n";
        for (const QFileInfo& file : source.entryInfoList(QDir::Files)) {
            QFile in(file.filePath());
            if (!in.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QByteArray text = in.readAll();
            QFile out(root_.filePath(module + u'/' + file.fileName()));
            if (out.open(QIODevice::WriteOnly)) {
                out.write(text);
            }
            if (file.suffix() == QLatin1String("qml")) {
                qmldir += (text.contains("\npragma Singleton") ? "singleton " : "")
                        + file.completeBaseName().toUtf8() + " 1.0 " + file.fileName().toUtf8()
                        + "\n";
            }
        }
        QFile index(root_.filePath(module + QStringLiteral("/qmldir")));
        if (index.open(QIODevice::WriteOnly)) {
            index.write(qmldir);
        }
    }
    QTemporaryDir root_;
};

/// Set up before QApplication, as main.cpp does.
inline void prepareEnvironment()
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // Pictures come from the software renderer: every machine has one.
    if (!qEnvironmentVariableIsSet("ALOHA_WINDOW_GL")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
    // A folder of its own: two runs at once would empty each other's cache.
    QCoreApplication::setApplicationName(
        QStringLiteral("tst_AlohaWindow-%1-%2")
            .arg(qEnvironmentVariable("ALOHA_LOOK", QStringLiteral("system")))
            .arg(QCoreApplication::applicationPid()));
}

inline void removeTestData()
{
    for (const auto place : {QStandardPaths::AppDataLocation, QStandardPaths::CacheLocation}) {
        const QString dir = QStandardPaths::writableLocation(place);
        if (dir.contains(QCoreApplication::applicationName())) {
            QDir(dir).removeRecursively();
        }
    }
}

class WindowApp {
public:
    struct Options {
        bool signedIn = true;
        QSize size{1180, 820};
        bool serverMenu = false;   ///< act as if the system shows the menus (macOS)
        bool nextcloud = false;
        QString accountDisplayName = QStringLiteral("alice");
        QString accountHandle = QStringLiteral("alice@cloud.example");
        bool expiredAccount = false;
    };

    explicit WindowApp(const QmlModules& modules, const platform::LookChoice& look, Options options,
                       std::function<void(network::testing::MockServer&)> prepare = {})
        : modules_(modules), appearance_(look.look)
    {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
        QSettings().clear();
        removeCache();
        platform::CredentialStore::setOverride(&credentials_);
        QSettings().setValue(QStringLiteral("onboarding/pledgeVersion"), 1);
        if (options.signedIn || options.expiredAccount) {
            seedAccount(options);
        }
        if (prepare) {
            prepare(server);
        }
        tokens_.setPlatformLook(look.look == QLatin1String("fluent")    ? design::Look::Fluent
                                : look.look == QLatin1String("adwaita") ? design::Look::Adwaita
                                : look.look == QLatin1String("breeze")  ? design::Look::Breeze
                                                                        : design::Look::Aloha,
                                {});
        ui::followTokens(&tokens_, look.quickStyle);
        session = std::make_unique<ui::SessionController>(&timeline, &thread, &composer,
                                                          &notifications, &tokens_, &server);
        session->setExternalUrlOpener([this](const QUrl& url) { opened.append(url); });

        ui::DesktopController::Services services;
        services.notifications = &silent_;
        services.badge = &badge_;
        desktop = std::make_unique<ui::DesktopController>(session.get(), &notifications, services);

        menu.build();
        const auto update = [this] {
            for (const platform::ActionSpec& spec : platform::ActionTable::visible()) {
                menu.setEnabled(spec.id, session->actionEnabled(spec.id));
            }
        };
        update();
        QObject::connect(session.get(), &ui::SessionController::actionsChanged, &menu, update);
        chrome.setNativeMenuBar(options.serverMenu);
        chrome.setLook(look, &appearance_);
        media_ = std::make_unique<ui::MediaActions>(session->networkAccessManager());

        engine->setNetworkAccessManagerFactory(&network);
        engine->addImportPath(modules_.importPath());
        engine->addImageProvider(QString::fromLatin1(media::BlurHashProvider::kId),
                                new media::BlurHashProvider);
        engine->addImageProvider(QString::fromLatin1(ui::IconProvider::kId), new ui::IconProvider);
        // No picture is ever fetched: avatars stay initials.
        engine->addImageProvider(QString::fromLatin1(ui::RoundImageProvider::kId),
                                new ui::RoundImageProvider([]() -> QNetworkAccessManager* {
                                    return nullptr;
                                }));
        QQmlContext* c = engine->rootContext();
        c->setContextProperty(QStringLiteral("timelineModel"), &timeline);
        c->setContextProperty(QStringLiteral("session"), session.get());
        c->setContextProperty(QStringLiteral("threadModel"), &thread);
        c->setContextProperty(QStringLiteral("composer"), &composer);
        c->setContextProperty(QStringLiteral("notificationModel"), &notifications);
        c->setContextProperty(QStringLiteral("mediaActions"), media_.get());
        c->setContextProperty(QStringLiteral("chrome"), &chrome);
        c->setContextProperty(QStringLiteral("appMenu"), &menu);
        c->setContextProperty(QStringLiteral("tokens"), &tokens_);
        c->setContextProperty(QStringLiteral("settings"), session->settings());
        c->setContextProperty(QStringLiteral("desktop"), desktop.get());
        c->setContextProperty(QStringLiteral("aboutApp"), &about_);
        c->setContextProperty(QStringLiteral("updates"), &updates_);
        c->setContextProperty(QStringLiteral("startupOpenMedia"), false);
        c->setContextProperty(QStringLiteral("startupMode"), 0);
        QObject::connect(engine.get(), &QQmlEngine::warnings, engine.get(), [this](const QList<QQmlError>& list) {
            for (const QQmlError& e : list) {
                warnings.append(e.toString());
            }
        });
        engine->load(modules_.url(QStringLiteral("Main.qml")));
        window = qobject_cast<QQuickWindow*>(engine->rootObjects().value(0));
        if (window != nullptr) {
            window->resize(options.size);
            window->show();
            window->requestActivate();
        }
    }

    ~WindowApp()
    {
        // The windows go before the models they read.
        for (QObject* root : engine->rootObjects()) {
            delete root;
        }
        engine.reset();
        desktop.reset();
        session.reset();
        platform::CredentialStore::setOverride(nullptr);
        removeCache();
    }

    // ---- Looking at the window -------------------------------------------

    /// Evaluates `js` where Main.qml's ids are known.
    QVariant eval(const QString& js)
    {
        QQmlExpression e(QQmlEngine::contextForObject(window), window, js);
        const QVariant value = e.evaluate();
        if (e.hasError()) {
            qWarning("eval %s: %s", qPrintable(js), qPrintable(e.error().toString()));
        }
        return value;
    }
    QObject* object(const QString& id) { return eval(id).value<QObject*>(); }
    QQuickItem* item(const QString& id) { return qobject_cast<QQuickItem*>(object(id)); }

    /// Every item under `root` (default: the window), overlays included.
    static QList<QQuickItem*> items(QQuickItem* root)
    {
        QList<QQuickItem*> out;
        if (root != nullptr) {
            out.append(root);
            for (QQuickItem* child : root->childItems()) {
                out += items(child);
            }
        }
        return out;
    }
    static QString accessibleName(QObject* o)
    {
        QAccessibleInterface* i = QAccessible::queryAccessibleInterface(o);
        return i != nullptr ? i->text(QAccessible::Name) : QString();
    }
    static QAccessible::Role accessibleRole(QObject* o)
    {
        QAccessibleInterface* i = QAccessible::queryAccessibleInterface(o);
        return i != nullptr ? i->role() : QAccessible::NoRole;
    }
    /// The first shown item with this accessible name (and role).
    QQuickItem* named(const QString& name, QAccessible::Role role = QAccessible::NoRole,
                      QQuickWindow* in = nullptr)
    {
        for (QQuickItem* i : items((in != nullptr ? in : window)->contentItem())) {
            if (i->isVisible() && accessibleName(i) == name
                && (role == QAccessible::NoRole || accessibleRole(i) == role)) {
                return i;
            }
        }
        return nullptr;
    }
    /// The first shown item whose class name starts with `type` ("StatusRow").
    QQuickItem* ofType(const QString& type, QQuickItem* under = nullptr)
    {
        for (QQuickItem* i : items(under != nullptr ? under : window->contentItem())) {
            if (i->isVisible() && isType(i, type)) {
                return i;
            }
        }
        return nullptr;
    }
    static bool isType(const QObject* o, const QString& type)
    {
        const QString name = QString::fromLatin1(o->metaObject()->className());
        return name == type || name.startsWith(type + QLatin1String("_QMLTYPE"));
    }
    static QPoint centre(const QQuickItem* i)
    {
        return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint();
    }
    /// The middle of `i` once the layouts are done: what has just been shown
    /// still stands at 0, 0.
    static QPoint settledCentre(const QQuickItem* i)
    {
        QPoint at = centre(i);
        for (int still = 0, tries = 0; still < 2 && tries < 100; ++tries) {
            QTest::qWait(20);
            const QPoint now = centre(i);
            still = now == at ? still + 1 : 0;
            at = now;
        }
        return at;
    }
    void click(const QQuickItem* i, Qt::MouseButton button = Qt::LeftButton)
    {
        const QPoint at = settledCentre(i);
        QTest::mouseClick(i->window(), button, {}, at);
    }
    /// Whether the middle of `i` is really `i` (or part of it): nothing
    /// covers it there.
    static bool uncovered(const QQuickItem* i)
    {
        const QPointF at = i->mapToScene(QPointF(i->width() / 2, i->height() / 2));
        const QQuickItem* top = topAt(i->window()->contentItem(), at);
        for (const QQuickItem* p = top; p != nullptr; p = p->parentItem()) {
            if (p == i) {
                return true;
            }
        }
        return false;
    }

    void shot(const QString& name)
    {
        const QString directory = qEnvironmentVariable("ALOHA_WINDOW_SHOTS");
        if (directory.isEmpty() || window == nullptr) {
            return;
        }
        QTest::qWait(400);
        QQuickWindow* top = window;
        for (QWindow* w : QGuiApplication::topLevelWindows()) {
            auto* q = qobject_cast<QQuickWindow*>(w);
            if (q != nullptr && q != window && q->isVisible()) {
                top = q;
            }
        }
        QDir().mkpath(directory);
        top->grabWindow().save(QStringLiteral("%1/%2-%3.png").arg(directory, chrome.look(), name));
    }

    network::testing::MockServer server{network::testing::MockServer::Flavour::NextcloudRewritten};
    ui::TimelineModel timeline;
    ui::ThreadModel thread;
    ui::ComposerController composer;
    ui::NotificationModel notifications;
    std::unique_ptr<ui::SessionController> session;
    std::unique_ptr<ui::DesktopController> desktop;
    platform::MenuBar menu;
    ui::ChromeBridge chrome;
    QList<QUrl> opened;
    QStringList warnings;
    RecordingNetwork network;   ///< outlives the engine
    std::unique_ptr<QQmlApplicationEngine> engine = std::make_unique<QQmlApplicationEngine>();
    QQuickWindow* window = nullptr;

private:
    /// The topmost shown item with something to it at `at`.
    static const QQuickItem* topAt(const QQuickItem* root, QPointF at)
    {
        if (!root->isVisible() || root->opacity() <= 0) {
            return nullptr;
        }
        QList<QQuickItem*> children = root->childItems();
        std::stable_sort(children.begin(), children.end(),
                         [](const QQuickItem* a, const QQuickItem* b) { return a->z() < b->z(); });
        for (auto it = children.crbegin(); it != children.crend(); ++it) {
            if (const QQuickItem* hit = topAt(*it, at)) {
                return hit;
            }
        }
        const QVariant colour = root->property("color");   // an outline is not a cover
        const bool solid = root->flags().testFlag(QQuickItem::ItemHasContents)
                        && !(root->inherits("QQuickRectangle") && colour.value<QColor>().alpha() == 0);
        return solid && root->contains(root->mapFromScene(at)) ? root : nullptr;
    }
    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const char* suffix : {"", "-wal", "-shm"}) {
            QFile::remove(path + QLatin1String(suffix));
        }
    }
    void seedAccount(const Options& options)
    {
        store::Database db(store::Database::defaultFilePath());
        if (!db.open()) {
            qWarning("no test database");
        }
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = options.accountHandle;
        a.displayName = options.accountDisplayName;
        a.needsReauthentication = options.expiredAccount;
        a.serverAccountId = QStringLiteral("1");
        a.capabilities.apiBase = a.apiBase;
        if (options.nextcloud) a.capabilities.softwareName = QStringLiteral("nextcloud social");
        a.capabilities.onlyVideoFilter = true;
        a.capabilities.onlyMediaFilter = true;
        const QString id = accounts.upsert(a);
        if (!options.expiredAccount) {
            credentials_.store(QString::fromLatin1(platform::CredentialStore::kTokenService), id,
                               QStringLiteral("mock-access-token"));
        }
        QSettings().setValue(QStringLiteral("session/lastAccountId"), id);
    }

    const QmlModules& modules_;
    QTemporaryDir settingsDir_;
    platform::MemoryCredentialStore credentials_;
    platform::SystemAppearance appearance_;
    design::DesignTokens tokens_;
    SilentNotifications silent_;
    platform::NullBadgeService badge_;
    ui::AboutInfo about_;
    ui::UpdateChecker updates_{false, QStringLiteral("0.1.0")};   // asks nobody
    std::unique_ptr<ui::MediaActions> media_;
};

}  // namespace aloha::testing
