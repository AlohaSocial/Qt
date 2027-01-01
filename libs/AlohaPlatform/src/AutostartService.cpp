// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/AutostartService.h"
#include "aloha/platform/AppIdentity.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace aloha::platform {

AutostartService::~AutostartService() = default;

QString AutostartService::backgroundArgument()
{
    return QStringLiteral("--background");
}

QString AutostartService::executablePath()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty()) {
        return appImage;
    }
    return QCoreApplication::applicationFilePath();
}

bool NullAutostart::setEnabled(bool, QString* error)
{
    if (error != nullptr) {
        *error = reason_;
    }
    return false;
}

// ---- XDG autostart --------------------------------------------------------

XdgAutostart::XdgAutostart(QString directory, QString executable)
    : directory_(std::move(directory)), executable_(std::move(executable))
{
}

QString XdgAutostart::filePath() const
{
    return QDir(directory_).filePath(QString::fromLatin1(kFileName));
}

QString XdgAutostart::quoteArgument(const QString& argument)
{
    // Desktop Entry Specification, "The Exec key": an argument holding a
    // reserved character is quoted, and inside the quotes ", `, $ and \ are
    // escaped with a backslash.
    static const QString reserved = QStringLiteral(" \t\n\"'\\><~|&;$*?#()`");
    bool needsQuotes = argument.isEmpty();
    for (const QChar c : argument) {
        if (reserved.contains(c)) {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return argument;
    }
    QString out = QStringLiteral("\"");
    for (const QChar c : argument) {
        if (c == u'"' || c == u'`' || c == u'$' || c == u'\\') {
            out += u'\\';
        }
        out += c;
    }
    out += u'"';
    // The value is also a string in a key file, where a backslash is itself
    // an escape: each one doubles.
    out.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    return out;
}

QString XdgAutostart::desktopEntry(const QString& executable)
{
    return QStringLiteral(
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=Aloha Social\n"
               "Comment=Starts Aloha Social in the tray, so notifications arrive\n"
               "Exec=%1 %2\n"
               "Icon=com.nextcloud.AlohaSocial\n"
               "Terminal=false\n"
               "X-GNOME-Autostart-enabled=true\n")
        .arg(quoteArgument(executable), AutostartService::backgroundArgument());
}

AutostartService::State XdgAutostart::state() const
{
    return QFile::exists(filePath()) ? State::On : State::Off;
}

bool XdgAutostart::setEnabled(bool enabled, QString* error)
{
    if (!enabled) {
        if (QFile::exists(filePath()) && !QFile::remove(filePath())) {
            if (error != nullptr) {
                *error = QObject::tr("Could not remove %1.").arg(filePath());
            }
            return false;
        }
        return true;
    }
    if (!QDir().mkpath(directory_)) {
        if (error != nullptr) {
            *error = QObject::tr("Could not create %1.").arg(directory_);
        }
        return false;
    }
    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly)
        || file.write(desktopEntry(executable_).toUtf8()) < 0 || !file.commit()) {
        if (error != nullptr) {
            *error = QObject::tr("Could not write %1.").arg(filePath());
        }
        return false;
    }
    return true;
}

// ---- The Windows Run key --------------------------------------------------

RegistryAutostart::RegistryAutostart(std::unique_ptr<QSettings> runKey, QString executable)
    : runKey_(std::move(runKey)), executable_(std::move(executable))
{
}

RegistryAutostart::~RegistryAutostart() = default;

QString RegistryAutostart::command(const QString& executable)
{
    return QStringLiteral("\"%1\" %2")
        .arg(QDir::toNativeSeparators(executable), AutostartService::backgroundArgument());
}

AutostartService::State RegistryAutostart::state() const
{
    return runKey_->contains(QString::fromLatin1(kValueName)) ? State::On : State::Off;
}

bool RegistryAutostart::setEnabled(bool enabled, QString* error)
{
    if (enabled) {
        runKey_->setValue(QString::fromLatin1(kValueName), command(executable_));
    } else {
        runKey_->remove(QString::fromLatin1(kValueName));
    }
    runKey_->sync();
    if (runKey_->status() != QSettings::NoError) {
        if (error != nullptr) {
            *error = QObject::tr("Windows did not accept the change.");
        }
        return false;
    }
    return true;
}

// ---- The factory ----------------------------------------------------------

#if defined(Q_OS_MACOS)
std::unique_ptr<AutostartService> createLoginItemAutostart();   // _mac.mm
#elif defined(Q_OS_LINUX)
std::unique_ptr<AutostartService> createPortalAutostart();   // PortalAutostart.cpp
#endif

std::unique_ptr<AutostartService> AutostartService::create()
{
#if defined(Q_OS_MACOS)
    return createLoginItemAutostart();
#elif defined(Q_OS_WIN)
    // An MSIX install lives at a versioned immutable path, and the registry
    // Run value is virtualized. Do not promise a startup entry that will fail.
    if (hasWindowsPackageIdentity()) {
        return std::make_unique<NullAutostart>(
            QObject::tr("Opening at login is not available on this system."));
    }
    return std::make_unique<RegistryAutostart>(
        std::make_unique<QSettings>(QString::fromLatin1(RegistryAutostart::kRunKey),
                                    QSettings::NativeFormat),
        executablePath());
#elif defined(Q_OS_LINUX)
    // In a Flatpak the sandbox cannot write the host's autostart directory;
    // the Background portal is the way there.
    if (QFile::exists(QStringLiteral("/.flatpak-info"))) {
        return createPortalAutostart();
    }
    return std::make_unique<XdgAutostart>(
        QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
            .filePath(QStringLiteral("autostart")),
        executablePath());
#else
    return std::make_unique<NullAutostart>(
        QObject::tr("Opening at login is not available on this system."));
#endif
}

}  // namespace aloha::platform
