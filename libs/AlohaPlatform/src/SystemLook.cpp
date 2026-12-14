// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/SystemLook.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPalette>
#include <QRegularExpression>

#include <functional>

#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#define ALOHA_HAS_PORTAL 1
#endif

namespace aloha::platform {

namespace {

#ifdef ALOHA_HAS_PORTAL
/// Receives the portal's SettingChanged, which QtDBus can only deliver to
/// a named slot.
class PortalListener : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const QString&, const QString&, const QVariant&)>;
    PortalListener(Callback callback, QObject* parent)
        : QObject(parent), callback_(std::move(callback)) {}
public Q_SLOTS:
    void settingChanged(const QString& ns, const QString& key, const QDBusVariant& value)
    {
        callback_(ns, key, value.variant());
    }
private:
    Callback callback_;
};
#endif

const QStringList kLooks{QStringLiteral("mac"), QStringLiteral("fluent"),
                         QStringLiteral("adwaita"), QStringLiteral("breeze")};

QString currentOs()
{
#if defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#else
    return QStringLiteral("linux");
#endif
}

}  // namespace

QString lookFor(const QString& os, const QString& xdgCurrentDesktop, const QString& override)
{
    const QString forced = override.trimmed().toLower();
    if (kLooks.contains(forced)) {
        return forced;
    }
    if (os == QLatin1String("macos")) {
        return QStringLiteral("mac");
    }
    if (os == QLatin1String("windows")) {
        return QStringLiteral("fluent");
    }
    // XDG_CURRENT_DESKTOP is a colon-separated list, most specific first
    // ("ubuntu:GNOME", "KDE"). The Qt desktops get Breeze; GNOME and every
    // GTK desktop get Adwaita, which is also the safest guess for a desktop
    // nobody has heard of, since most Linux apps a person sees are GTK.
    const QStringList desktops = xdgCurrentDesktop.toUpper().split(u':', Qt::SkipEmptyParts);
    for (const QString& desktop : desktops) {
        if (desktop == QLatin1String("KDE") || desktop == QLatin1String("LXQT")
            || desktop == QLatin1String("TRINITY")) {
            return QStringLiteral("breeze");
        }
    }
    return QStringLiteral("adwaita");
}

QString quickStyleFor(const QString& look, const QStringList& installed, const QString& override)
{
    const QString forced = override.trimmed();
    if (!forced.isEmpty()
        && (installed.contains(forced) || forced == QLatin1String("AlohaStyle")
            || forced == QLatin1String("Basic") || forced == QLatin1String("Fusion"))) {
        return forced;
    }
    // macOS: the native macOS style refuses customization, and Basic
    // carries fixed colours of its own that ignore the application palette;
    // AlohaStyle's mac flavour draws AppKit-sized controls from the tokens.
    if (look == QLatin1String("fluent") && installed.contains(QStringLiteral("FluentWinUI3"))) {
        return QStringLiteral("FluentWinUI3");
    }
    // KDE's own style draws through the person's Breeze (or other) QStyle
    // and colour scheme — the real thing, where Plasma has installed it.
    if (look == QLatin1String("breeze")
        && installed.contains(QStringLiteral("org.kde.desktop"))) {
        return QStringLiteral("org.kde.desktop");
    }
    return QStringLiteral("AlohaStyle");
}

QStringList installedQuickStyles(const QStringList& importPaths)
{
    QStringList found;
    const auto has = [&importPaths](const QString& relative) {
        for (const QString& path : importPaths) {
            if (path.startsWith(QLatin1String("qrc:")) || path.startsWith(u':')) {
                continue;
            }
            if (QFileInfo::exists(QDir(path).filePath(relative))) {
                return true;
            }
        }
        return false;
    };
    if (has(QStringLiteral("QtQuick/Controls/FluentWinUI3/qmldir"))) {
        found << QStringLiteral("FluentWinUI3");
    }
    if (has(QStringLiteral("org/kde/desktop/qmldir"))) {
        found << QStringLiteral("org.kde.desktop");
    }
    return found;
}

LookChoice chooseLook(const QStringList& importPaths)
{
    LookChoice choice;
    choice.look = lookFor(currentOs(), qEnvironmentVariable("XDG_CURRENT_DESKTOP"),
                          qEnvironmentVariable("ALOHA_LOOK"));
    choice.quickStyle = quickStyleFor(choice.look, installedQuickStyles(importPaths),
                                      qEnvironmentVariable("ALOHA_STYLE"));
    choice.headerBar = choice.look == QLatin1String("adwaita")
                    && qEnvironmentVariableIntValue("ALOHA_NO_CSD") == 0;
    choice.primaryMenu = choice.look == QLatin1String("adwaita");
    return choice;
}

WindowButtons parseButtonLayout(const QString& layout)
{
    static const QStringList known{QStringLiteral("minimize"), QStringLiteral("maximize"),
                                   QStringLiteral("close")};
    WindowButtons buttons;
    const qsizetype colon = layout.indexOf(u':');
    const QString left = colon < 0 ? QString() : layout.left(colon);
    const QString right = colon < 0 ? layout : layout.mid(colon + 1);
    const auto names = [](const QString& side) {
        QStringList out;
        for (const QString& name : side.split(u',', Qt::SkipEmptyParts)) {
            const QString trimmed = name.trimmed();
            if (known.contains(trimmed) && !out.contains(trimmed)) {
                out << trimmed;
            }
        }
        return out;
    };
    buttons.left = names(left);
    buttons.right = names(right);
    return buttons;
}

QFont parseGnomeFont(const QString& fontName)
{
    // Pango's description: family, then style words, then a size in points.
    static const QRegularExpression sizeAtEnd(QStringLiteral("\\s+(\\d+(?:\\.\\d+)?)\\s*$"));
    QString rest = fontName.trimmed();
    double size = 0;
    const QRegularExpressionMatch match = sizeAtEnd.match(rest);
    if (match.hasMatch()) {
        size = match.captured(1).toDouble();
        rest = rest.left(match.capturedStart()).trimmed();
    }
    static const QStringList styleWords{
        QStringLiteral("Bold"), QStringLiteral("Italic"), QStringLiteral("Oblique"),
        QStringLiteral("Regular"), QStringLiteral("Medium"), QStringLiteral("Light"),
        QStringLiteral("Semi-Bold"), QStringLiteral("SemiBold"), QStringLiteral("Book")};
    QFont font;
    while (true) {
        const qsizetype space = rest.lastIndexOf(u' ');
        if (space < 0) {
            break;
        }
        const QString word = rest.mid(space + 1);
        if (!styleWords.contains(word, Qt::CaseInsensitive)) {
            break;
        }
        if (word.compare(QLatin1String("Bold"), Qt::CaseInsensitive) == 0) {
            font.setBold(true);
        } else if (word.compare(QLatin1String("Italic"), Qt::CaseInsensitive) == 0
                   || word.compare(QLatin1String("Oblique"), Qt::CaseInsensitive) == 0) {
            font.setItalic(true);
        }
        rest = rest.left(space).trimmed();
    }
    font.setFamily(rest);
    if (size > 0) {
        font.setPointSizeF(size);
    }
    return font;
}

SystemAppearance::SystemAppearance(const QString& look, QObject* parent)
    : QObject(parent), look_(look)
{
    if (look_ == QLatin1String("adwaita")) {
        // GNOME's default until the portal says otherwise.
        buttons_ = parseButtonLayout(QStringLiteral("appmenu:close"));
    }
    readFromQt();
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        app->installEventFilter(this);
    }
    readFromPortal();
}

bool SystemAppearance::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == QCoreApplication::instance()
        && event->type() == QEvent::ApplicationPaletteChange) {
        const QColor before = accent_;
        readFromQt();
        if (accent_ != before) {
            Q_EMIT changed();
        }
    }
    return QObject::eventFilter(watched, event);
}

void SystemAppearance::readFromQt()
{
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) == nullptr) {
        return;
    }
    // Qt fills the Accent role from the system on Windows and macOS, and
    // from the colour scheme on Plasma. On GNOME it is Qt's default blue,
    // which is not the person's; the portal answers there instead.
    if (look_ != QLatin1String("adwaita")) {
        const QPalette palette = QGuiApplication::palette();
        accent_ = palette.color(QPalette::Accent);
    }
}

void SystemAppearance::readFromPortal()
{
#ifdef ALOHA_HAS_PORTAL
    if (look_ != QLatin1String("adwaita")) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
    const QString path = QStringLiteral("/org/freedesktop/portal/desktop");
    const QString iface = QStringLiteral("org.freedesktop.portal.Settings");
    const auto read = [&](const QString& ns, const QString& key) {
        QDBusMessage call = QDBusMessage::createMethodCall(service, path, iface,
                                                           QStringLiteral("ReadOne"));
        call << ns << key;
        QDBusMessage reply = bus.call(call, QDBus::Block, 400);
        if (reply.type() != QDBusMessage::ReplyMessage) {
            // Portals before version 2 only have Read, which wraps the value
            // in one more variant.
            call = QDBusMessage::createMethodCall(service, path, iface, QStringLiteral("Read"));
            call << ns << key;
            reply = bus.call(call, QDBus::Block, 400);
        }
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            applyPortalValue(ns, key, reply.arguments().constFirst());
        }
    };
    read(QStringLiteral("org.freedesktop.appearance"), QStringLiteral("accent-color"));
    read(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("font-name"));
    read(QStringLiteral("org.gnome.desktop.wm.preferences"), QStringLiteral("button-layout"));

    auto* listener = new PortalListener(
        [this](const QString& ns, const QString& key, const QVariant& value) {
            applyPortalValue(ns, key, value);
            Q_EMIT changed();
        },
        this);
    bus.connect(service, path, iface, QStringLiteral("SettingChanged"), listener,
                SLOT(settingChanged(QString,QString,QDBusVariant)));
#endif
}

void SystemAppearance::applyPortalValue(const QString& ns, const QString& key,
                                        const QVariant& raw)
{
#ifdef ALOHA_HAS_PORTAL
    // Unwrap however many variants the portal version put around it.
    QVariant value = raw;
    while (value.canConvert<QDBusVariant>() && value.userType() == qMetaTypeId<QDBusVariant>()) {
        value = value.value<QDBusVariant>().variant();
    }
    if (ns == QLatin1String("org.freedesktop.appearance") && key == QLatin1String("accent-color")) {
        // (ddd), each in [0, 1]; anything outside means "no accent".
        if (value.userType() == qMetaTypeId<QDBusArgument>()) {
            const auto arg = value.value<QDBusArgument>();
            double r = -1;
            double g = -1;
            double b = -1;
            arg.beginStructure();
            arg >> r >> g >> b;
            arg.endStructure();
            const auto in = [](double c) { return c >= 0.0 && c <= 1.0; };
            accent_ = in(r) && in(g) && in(b)
                ? QColor::fromRgbF(static_cast<float>(r), static_cast<float>(g),
                                   static_cast<float>(b))
                : QColor();
        }
    } else if (key == QLatin1String("font-name")) {
        font_ = parseGnomeFont(value.toString());
    } else if (key == QLatin1String("button-layout")) {
        buttons_ = parseButtonLayout(value.toString());
    }
#else
    Q_UNUSED(ns)
    Q_UNUSED(key)
    Q_UNUSED(raw)
#endif
}

}  // namespace aloha::platform

#ifdef ALOHA_HAS_PORTAL
#include "SystemLook.moc"
#endif
