// SPDX-License-Identifier: GPL-3.0-or-later

// 01 §7 — QApplication rather than QGuiApplication, solely so QMenuBar
// produces a real macOS menu bar, QSystemTrayIcon works, and the file dialogs
// are the system's. No QWidget is ever shown.

#include "DesktopAssets.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDir>
#include <QIcon>
#include <QFontDatabase>
#include <QLibraryInfo>
#include <QPalette>
#include <QQuickStyle>
#include <QSettings>
#include <QtQml/qqmlextensionplugin.h>

// 05 §2 — the app's own style (app/style/AlohaStyle), linked in statically.
Q_IMPORT_QML_PLUGIN(AlohaStylePlugin)
#include <QSurfaceFormat>
#include <QQuickWindow>
#include <QTimer>
#include <QTranslator>

#include "ScreenshotCapture.h"
#include "aloha/design/DesignTokens.h"
#include "aloha/media/BlurHashProvider.h"
#include "aloha/media/MpvPlayer.h"
#include "aloha/platform/ActionTable.h"
#include "aloha/platform/AppIdentity.h"
#include "aloha/platform/AutostartService.h"
#include "aloha/platform/BadgeService.h"
#include "aloha/platform/MenuBar.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/platform/NowPlayingService.h"
#include "aloha/platform/TrayService.h"
#include "aloha/platform/SystemLook.h"
#include "aloha/ui/ChromeBridge.h"
#include "aloha/ui/DesktopController.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/MediaActions.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/SessionController.h"
#include <QFileOpenEvent>
#include "aloha/platform/SingleInstance.h"
#include "aloha/platform/GlobalShortcut.h"

#include "aloha/ui/IconProvider.h"
#include "aloha/ui/ImageCache.h"
#include "aloha/ui/RoundImageProvider.h"
#include <QNetworkAccessManager>
#include "aloha/ui/AboutInfo.h"
#include "aloha/ui/StylePalette.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/UpdateChecker.h"
#include "aloha/ui/TimelineModel.h"

namespace {

// G08 — macOS hands links (alohasocial://…) and "Open With" files to the
// running app as events, not as arguments.
class FileOpenRouter : public QObject {
public:
    explicit FileOpenRouter(aloha::ui::SessionController* session) : session_(session) {}
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::FileOpen) {
            auto* open = static_cast<QFileOpenEvent*>(event);
            const QString target = open->url().isLocalFile() ? open->file() : open->url().toString();
            session_->handleLaunch({QCoreApplication::applicationFilePath(), target});
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    aloha::ui::SessionController* session_;
};

}  // namespace

int main(int argc, char* argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("Nextcloud"));
    QCoreApplication::setApplicationName(QStringLiteral("Aloha Social"));
    QCoreApplication::setApplicationVersion(aloha::platform::appVersion());
    // Settings in a folder of their own, for test runs and demos. On macOS they
    // are the person's real ones even when HOME points elsewhere.
    if (const QString dir = qEnvironmentVariable("ALOHA_SETTINGS_DIR"); !dir.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir);
    }

    // 12 §2 — the screen tour. The window grabs itself rather than relying on
    // an OS screen-capture permission, which CI does not have either. The
    // pixel assertions the theme tests need read these files.
    QCommandLineParser parser;
    QCommandLineOption shotOption(QStringLiteral("screenshot"),
                                  QStringLiteral("Render one frame to <file> and exit."),
                                  QStringLiteral("file"));
    QCommandLineOption connectOption(QStringLiteral("connect"),
                                     QStringLiteral("Connect to <server> at launch."),
                                     QStringLiteral("server"));
    QCommandLineOption mediaOption(QStringLiteral("open-media"),
                                   QStringLiteral("Open the first post's media "
                                                  "in the viewer once loaded."));
    QCommandLineOption modeOption(QStringLiteral("mode"),
                                  QStringLiteral("Open mode <n> at launch "
                                                 "(0 My Feed, 1 Activities, "
                                                 "2 Photos, 3 Videos, 4 Shorts, "
                                                 "9 News)."),
                                  QStringLiteral("n"));
    QCommandLineOption threadOption(QStringLiteral("open-first-thread"),
                                    QStringLiteral("Open the first post's thread "
                                                   "once connected."));
    QCommandLineOption gateOption(QStringLiteral("mpv-gate"),
                                  QStringLiteral("Run the Phase 0 video gate on <file>."),
                                  QStringLiteral("video"));
    QCommandLineOption desktopAssetsOption(QStringLiteral("check-desktop-assets"),
                                            QStringLiteral("Verify installed desktop theme assets."));
    // Tools of the people who build the app, not of the people who use it.
    for (QCommandLineOption* tool : {&gateOption, &threadOption, &mediaOption,
                                     &desktopAssetsOption}) {
        tool->setFlags(QCommandLineOption::HiddenFromHelp);
    }
    parser.addOption(shotOption);
    parser.addOption(desktopAssetsOption);
    parser.addOption(gateOption);
    parser.addOption(connectOption);
    parser.addOption(threadOption);
    parser.addOption(modeOption);
    parser.addOption(mediaOption);
    // G116 — what a login launch passes on Windows and Linux.
    QCommandLineOption backgroundOption(
        aloha::platform::AutostartService::backgroundArgument().mid(2),
        QStringLiteral("Start in the tray, without a window (used at login)."));
    parser.addOption(backgroundOption);
    // G08 — launch routes: `--compose [text]`, `--open <url>`, and any
    // alohasocial:// link, web link or file given without an option.
    QCommandLineOption composeOption(QStringLiteral("compose"),
                                     QStringLiteral("Open the composer (with [text] as positional argument)."));
    QCommandLineOption openOption(QStringLiteral("open"),
                                  QStringLiteral("Open <url>: a post, a profile or an alohasocial:// link."),
                                  QStringLiteral("url"));
    parser.addOption(composeOption);
    parser.addOption(openOption);
    parser.addPositionalArgument(QStringLiteral("links"),
                                 QStringLiteral("Links or media files to open."), QStringLiteral("[links…]"));
    const QCommandLineOption help = parser.addHelpOption();
    const QCommandLineOption versionOption = parser.addVersionOption();
    // --help and --version answer on a machine without a display too, so
    // before the real application object, which needs one.
    {
        QStringList arguments;
        for (int i = 0; i < argc; ++i) {
            arguments << QString::fromLocal8Bit(argv[i]);
        }
        parser.parse(arguments);
        if (parser.isSet(help) || parser.isSet(versionOption)) {
            QCoreApplication core(argc, argv);
            if (parser.isSet(versionOption)) {
                parser.showVersion();
            }
            parser.showHelp();
        }
    }

    // 01 §8 — forced before the application object is constructed. libmpv's
    // render context offers OPENGL and SW, and the OpenGL path is the only
    // hardware one available uniformly across the three platforms.
    // Backend is selectable while the vibrancy question is settled:
    // OpenGL is what libmpv's render API needs, Metal is what a translucent
    // window needs on macOS.
    if (qEnvironmentVariableIntValue("ALOHA_METAL") != 0) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal);
    } else {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    }

    // A translucent QQuickWindow needs an alpha channel in the surface
    // format, requested before any window is created. Without it the window
    // composites against black however transparent its clear colour is —
    // which is what the first vibrancy attempt actually hit.
    {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setAlphaBufferSize(8);
        QSurfaceFormat::setDefaultFormat(format);
    }

    // Native glyph rendering blits CoreText's subpixel-antialiased output
    // straight into the backing store, which on a translucent surface lands
    // as opaque white boxes with colour-fringed text. Distance-field text
    // composites correctly against alpha and is what a vibrant window needs.
    QQuickWindow::setTextRenderType(QQuickWindow::QtTextRendering);

    QApplication app(argc, argv);
    aloha::app::configurePackagedIconFallback();
    // 05 §2 — the chrome follows local convention. The look is decided once,
    // before any QML loads: Windows 11's Fluent style, KDE's own style on
    // Plasma (drawn by the person's Breeze and colour scheme), the app's own
    // Adwaita-faithful style on GNOME and its mac flavour on macOS (the
    // native macOS style refuses customization, and Basic's fixed colours
    // ignore the application palette).
    QStringList importPaths{QLibraryInfo::path(QLibraryInfo::QmlImportsPath),
                            QCoreApplication::applicationDirPath() + QStringLiteral("/qml")};
    for (const char* variable : {"QML_IMPORT_PATH", "QML2_IMPORT_PATH"}) {
        importPaths += qEnvironmentVariable(variable).split(QDir::listSeparator(),
                                                            Qt::SkipEmptyParts);
    }
    const aloha::platform::LookChoice look = aloha::platform::chooseLook(importPaths);
    QQuickStyle::setStyle(look.quickStyle);
    aloha::platform::SystemAppearance systemAppearance(look.look);
    // GNOME's interface font reaches Qt through no platform theme reliably;
    // the portal said what it is.
    if (systemAppearance.hasFont()) {
        QApplication::setFont(systemAppearance.font());
    }
#ifdef Q_OS_WIN
    // Windows 11's own apps set text in Segoe UI Variable at WinUI's 14 px
    // body; Qt's default is the older Segoe UI at 9 pt.
    if (look.look == QLatin1String("fluent")
        && QFontDatabase::hasFamily(QStringLiteral("Segoe UI Variable Text"))) {
        QFont font(QStringLiteral("Segoe UI Variable Text"));
        font.setPointSizeF(10.5);
        QApplication::setFont(font);
    }
#endif
    if (parser.isSet(desktopAssetsOption)) {
        return aloha::app::checkDesktopAssets() ? 0 : 1;
    }

    // The desktop's name for this app: the Wayland app id, the window icon
    // and grouping in docks and task bars, the notification's sender.
    QGuiApplication::setDesktopFileName(QString::fromLatin1(aloha::platform::kAppId));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Aloha Social"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/window-256.png")));
    aloha::platform::claimAppIdentity();

    // 12 §4 — the English catalog is installed first and unconditionally, so
    // it is the fallback beneath any other language: it carries the plural
    // forms ("1 minute") that untranslated source text cannot.
    QTranslator english;
    if (english.load(QStringLiteral(":/i18n/alohasocial_en.qm"))) {
        QCoreApplication::installTranslator(&english);
    }
    // G108 — then the person's language, which wins where it has a string,
    // and Qt's own (the file and colour dialogs) where it is installed.
    // ALOHA_LANG overrides the system for testing (de, en …).
    const QLocale uiLocale = qEnvironmentVariableIsSet("ALOHA_LANG")
                                 ? QLocale(qEnvironmentVariable("ALOHA_LANG")) : QLocale::system();
    QLocale::setDefault(uiLocale);
    QTranslator own;
    if (own.load(uiLocale, QStringLiteral("alohasocial"), QStringLiteral("_"), QStringLiteral(":/i18n"))
        && !own.language().startsWith(QLatin1String("en"))) {
        QCoreApplication::installTranslator(&own);
    }
    QTranslator qtBase;
    if (qtBase.load(uiLocale, QStringLiteral("qtbase"), QStringLiteral("_"),
                    QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(&qtBase);
    }

    aloha::ui::TimelineModel timelineModel;

    aloha::ui::ThreadModel threadModel;
    aloha::ui::ComposerController composer(nullptr);
    aloha::ui::NotificationModel notificationModel;
    // 05 §3 — the design tokens are the single definition of every semantic
    // role. Theme.qml binds to these rather than holding literals, so the
    // contrast guarantees in 12 §3 are asserted by tst_AlohaDesign.
    aloha::design::DesignTokens tokens;
    // 05 §2 — the platform's colours, with the person's accent and, on
    // Plasma, their whole colour scheme.
    const auto designLook = [&look] {
        if (look.look == QLatin1String("fluent")) return aloha::design::Look::Fluent;
        if (look.look == QLatin1String("adwaita")) return aloha::design::Look::Adwaita;
        if (look.look == QLatin1String("breeze")) return aloha::design::Look::Breeze;
        return aloha::design::Look::Aloha;
    }();
    const auto systemColours = [&systemAppearance, &look] {
        aloha::design::SystemColours colours;
        colours.accent = systemAppearance.accent();
        if (look.look == QLatin1String("breeze")) {
            const QPalette palette = QGuiApplication::palette();
            colours.window = palette.color(QPalette::Window);
            colours.base = palette.color(QPalette::Base);
            colours.text = palette.color(QPalette::Text);
            colours.highlight = palette.color(QPalette::Highlight);
        }
        return colours;
    };
    tokens.setPlatformLook(designLook, systemColours());
    // Basic and the app's own style draw from the application palette;
    // it follows the tokens so a control never disagrees with its window.
    aloha::ui::followTokens(&tokens, look.quickStyle);
    QObject::connect(&systemAppearance, &aloha::platform::SystemAppearance::changed, &tokens,
                     [&tokens, systemColours] { tokens.setSystemColours(systemColours()); });
    aloha::ui::SessionController session(&timelineModel, &threadModel, &composer,
                                         &notificationModel, &tokens);
    // 05 §12 — the break reminder counts only while the application is
    // active; the window's own visibility is bound from Main.qml.
    session.breakReminder()->followApplicationState(&app);

    // Batch 4 — the desktop presence. Closing the main window is decided in
    // Main.qml (hide where the app keeps running, quit otherwise), so Qt's
    // own quit-on-last-window is off: the composer or Settings closing last
    // must not quit an app whose tray icon is still there.
    app.setQuitOnLastWindowClosed(false);
    const auto tray = aloha::platform::TrayService::create();
    const auto systemNotifications = aloha::platform::NotificationService::create(tray.get());
    const auto badge = aloha::platform::BadgeService::create();
    const auto autostart = aloha::platform::AutostartService::create();
    aloha::ui::DesktopController::Services desktopServices;
    desktopServices.notifications = systemNotifications.get();
    desktopServices.tray = tray.get();
    desktopServices.badge = badge.get();
    desktopServices.autostart = autostart.get();
    // G115 — New Post from anywhere, and on macOS from the Services menu.
    const auto globalShortcut = aloha::platform::GlobalShortcut::create();
    desktopServices.shortcut = globalShortcut.get();
    aloha::platform::GlobalShortcut::installTextService([&session](const QString& text) {
        session.composeWith(text, {});
    });
    aloha::ui::DesktopController desktop(&session, &notificationModel, desktopServices);
    // G112 — the system's Now Playing and media keys.
    const auto nowPlaying = aloha::platform::NowPlayingService::create();
    session.media()->setService(nowPlaying.get());
    QObject::connect(nowPlaying.get(), &aloha::platform::NowPlayingService::raiseRequested, &desktop,
                     &aloha::ui::DesktopController::showWindowRequested);

    // 05 §9 — native on macOS, in-window elsewhere, identical in content.
    // Items that need no view model (editing, the window, quitting) are
    // handled here; the session handles the Post menu and My Profile, and
    // Main.qml the rest. Each item is enabled from the same state its
    // on-screen control uses.
    aloha::platform::MenuBar menuBar;
    menuBar.build();
    QObject::connect(&menuBar, &aloha::platform::MenuBar::triggered, &app,
                     [](const QString& id) {
                         aloha::platform::MenuBar::performStandardAction(id);
                     });
    const auto updateMenu = [&menuBar, &session] {
        for (const aloha::platform::ActionSpec& spec :
             aloha::platform::ActionTable::visible()) {
            menuBar.setEnabled(spec.id, session.actionEnabled(spec.id));
        }
    };
    updateMenu();
    QObject::connect(&session, &aloha::ui::SessionController::actionsChanged, &menuBar,
                     updateMenu);

    aloha::ui::ChromeBridge chrome;
    chrome.setNativeMenuBar(menuBar.isNative());
    chrome.setLook(look, &systemAppearance);

    // 13 Phase 0 — MpvPlayer carries QML_ELEMENT but AlohaMedia is a plain
    // static library rather than a QML module, so the type is registered
    // here. Folding it into a proper Aloha.Media module is Phase 5 work.
    qmlRegisterType<aloha::media::MpvPlayer>("Aloha.Media", 1, 0, "MpvPlayer");

    parser.parse(app.arguments());

    // G08 — one Aloha Social per person: a second launch hands over what it
    // was asked for and leaves. Tours and the video gate run on their own.
    const bool tooling = parser.isSet(shotOption) || parser.isSet(gateOption);
    aloha::platform::SingleInstance instance(QString::fromLatin1(aloha::platform::kAppId));
    if (!tooling) {
        if (instance.forwardToRunning(app.arguments())) {
            return 0;
        }
        instance.listen();
    }

    // G84 — images on disk between runs. Declared first: the factory has
    // to outlive the engine.
    aloha::ui::ImageCacheFactory imageCache;
    // G85 — before the engine too: bindings still read it while it tears down.
    aloha::ui::AboutInfo about([] {
        QList<aloha::ui::AboutInfo::Library> out;
        for (const aloha::media::MediaLibrary& library : aloha::media::MpvPlayer::libraries()) {
            out.append({library.name, library.version, library.licence});
        }
        return out;
    });
#ifdef ALOHA_UPDATE_CHECK
    constexpr bool updateCheck = true;
#else
    constexpr bool updateCheck = false;
#endif
    aloha::ui::UpdateChecker updates(updateCheck, aloha::platform::appVersion());
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&imageCache);
    engine.addImageProvider(QString::fromLatin1(aloha::media::BlurHashProvider::kId),
                            new aloha::media::BlurHashProvider);
    engine.addImageProvider(QString::fromLatin1(aloha::ui::IconProvider::kId), new aloha::ui::IconProvider);
    // Avatars, cut round; fetched through a manager of the image cache's.
    engine.addImageProvider(QString::fromLatin1(aloha::ui::RoundImageProvider::kId),
                            new aloha::ui::RoundImageProvider([&imageCache]() {
                                thread_local QNetworkAccessManager* nam = imageCache.create(nullptr);
                                return nam;
                            }));
    engine.rootContext()->setContextProperty(QStringLiteral("timelineModel"),
                                             &timelineModel);
    engine.rootContext()->setContextProperty(QStringLiteral("session"), &session);
    engine.rootContext()->setContextProperty(QStringLiteral("threadModel"),
                                             &threadModel);
    engine.rootContext()->setContextProperty(QStringLiteral("composer"), &composer);
    engine.rootContext()->setContextProperty(QStringLiteral("notificationModel"),
                                             &notificationModel);
    aloha::ui::MediaActions mediaActions(session.networkAccessManager());
    engine.rootContext()->setContextProperty(QStringLiteral("mediaActions"),
                                             &mediaActions);
    engine.rootContext()->setContextProperty(QStringLiteral("chrome"), &chrome);
    engine.rootContext()->setContextProperty(QStringLiteral("appMenu"), &menuBar);
    engine.rootContext()->setContextProperty(QStringLiteral("tokens"), &tokens);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"),
                                             session.settings());
    engine.rootContext()->setContextProperty(QStringLiteral("desktop"), &desktop);
    engine.rootContext()->setContextProperty(QStringLiteral("aboutApp"), &about);
    engine.rootContext()->setContextProperty(QStringLiteral("updates"), &updates);
    if (!tooling) {
        updates.start();
    }
    engine.rootContext()->setContextProperty(QStringLiteral("startupOpenMedia"),
                                             parser.isSet(mediaOption));
    engine.rootContext()->setContextProperty(
        QStringLiteral("startupMode"),
        parser.isSet(modeOption) ? parser.value(modeOption).toInt() : 0);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);

    if (parser.isSet(connectOption)) {
        const QString server = parser.value(connectOption);
        QTimer::singleShot(0, &session, [&session, server] {
            session.connectToServer(server);
        });
    }

    if (parser.isSet(threadOption)) {
        QObject::connect(&session, &aloha::ui::SessionController::stateChanged,
                         &session, [&session, &timelineModel] {
            static bool opened = false;
            // Only once the server is actually reachable: firing on the
            // sample data asks a server that has not been chosen yet.
            if (!opened && session.connected() && timelineModel.rowCount() > 0) {
                opened = true;
                session.openThread(timelineModel.statusIdAt(0));
            }
        });
    }

    if (parser.isSet(gateOption)) {
        engine.rootContext()->setContextProperty(
            QStringLiteral("gateVideoSource"),
            QUrl::fromLocalFile(parser.value(gateOption)).toString());
        engine.loadFromModule("Aloha", "GateWindow");
    } else {
        engine.loadFromModule("Aloha", "Main");
    }


    // G08 — act on this launch's own routes once the window is up, and on
    // every later launch's when it hands them over. macOS sends links and
    // files as QFileOpenEvents rather than arguments.
    QObject::connect(&instance, &aloha::platform::SingleInstance::received,
                     &session, &aloha::ui::SessionController::handleLaunch);
    if (!tooling && (parser.isSet(composeOption) || parser.isSet(openOption)
                     || !parser.positionalArguments().isEmpty())) {
        const QStringList launch = app.arguments();
        QTimer::singleShot(0, &session, [&session, launch] { session.handleLaunch(launch); });
    }
    FileOpenRouter fileOpen(&session);
    app.installEventFilter(&fileOpen);

    if (parser.isSet(shotOption)) {
        const QString path = parser.value(shotOption);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        if (window == nullptr) {
            qCritical() << "Screenshot requested but no QQuickWindow was created";
            return 1;
        }
        // Grab after the scene graph has painted; a slow initial or re-exposed
        // window may need longer than the tour's minimum settling time.
        const int settleMs = parser.isSet(connectOption) ? 9000 : 1200;
        aloha::app::scheduleScreenshot(window, path, settleMs, &app,
                                      [](const QString& error) {
            if (!error.isEmpty()) {
                qCritical().noquote() << error;
            }
            QCoreApplication::exit(error.isEmpty() ? 0 : 1);
        });
    }

    // 05 §2 — the chrome is applied while the window exists but is still
    // hidden. Changing the style mask after Qt has computed its content
    // geometry leaves the content inset by the title-bar height, with an
    // unpainted band above it; the QML therefore starts invisible.
    const bool startHidden = !parser.isSet(shotOption) && !parser.isSet(gateOption)
                          && desktop.startHidden(parser.isSet(backgroundOption));
    for (QObject* root : engine.rootObjects()) {
        if (auto* window = qobject_cast<QQuickWindow*>(root)) {
            // G114 — the taskbar button the overlay badge sits on (Windows).
            badge->setWindow(window);
            // G116 — a login launch stays in the tray until asked for. Never
            // on macOS, where the chrome below needs the window shown first.
            if (startHidden) {
                continue;
            }
            // Shown first: replacing the NSWindow's contentView before Qt has
            // shown the window leaves Qt unable to order it on screen at all
            // — the process runs with zero windows.
            window->show();
            chrome.applyTo(window);
        }
    }

    return app.exec();
}
