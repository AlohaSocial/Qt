// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G116 — 09 §5. Open at login:
//
//   macOS    SMAppService.mainApp (Login Items). The app opens as usual; macOS
//            gives no way to tell a login launch from any other.
//   Windows  a value under HKCU\Software\Microsoft\Windows\CurrentVersion\Run
//   Linux    an XDG autostart entry, ~/.config/autostart/<id>.desktop; in a
//            Flatpak the Background portal, which asks the person
//
// Off by default, and nothing is written until the person turns it on. On
// Windows and Linux the entry passes --background, which starts the app in
// the tray without a window when the tray is shown.
//
// XdgAutostart and RegistryAutostart are plain file and settings writers,
// built on every platform, so the tests check the exact file and value on
// any machine without registering anything on it.

#include <QString>

#include <functional>
#include <memory>

class QSettings;

namespace aloha::platform {

class AutostartService {
public:
    enum class State {
        Off,
        On,
        /// macOS: registered, waiting for the person to allow it in System
        /// Settings → Login Items.
        NeedsApproval,
    };

    virtual ~AutostartService();

    [[nodiscard]] virtual bool available() const = 0;
    [[nodiscard]] virtual QString unavailableReason() const { return {}; }
    [[nodiscard]] virtual State state() const = 0;
    /// Returns false with `error` set when the system refused. Where the
    /// system asks the person first (the Flatpak portal) it is true as soon
    /// as the question is asked, and the answer handler hears the rest.
    virtual bool setEnabled(bool enabled, QString* error = nullptr) = 0;
    /// macOS: opens Login Items, where a pending approval is given.
    virtual void openSystemSettings() {}
    /// Called when a later answer is in, with what went wrong or nothing.
    void setAnswerHandler(std::function<void(const QString& error)> handler)
    {
        handler_ = std::move(handler);
    }

    [[nodiscard]] static std::unique_ptr<AutostartService> create();
    /// The argument a login launch carries on Windows and Linux.
    [[nodiscard]] static QString backgroundArgument();
    /// The executable a login should start: the AppImage when running from
    /// one (its own path is a temporary mount), else this binary.
    [[nodiscard]] static QString executablePath();

protected:
    void answered(const QString& error) const
    {
        if (handler_) {
            handler_(error);
        }
    }

private:
    std::function<void(const QString&)> handler_;
};

/// Nothing to register with.
class NullAutostart : public AutostartService {
public:
    explicit NullAutostart(QString reason) : reason_(std::move(reason)) {}
    [[nodiscard]] bool available() const override { return false; }
    [[nodiscard]] QString unavailableReason() const override { return reason_; }
    [[nodiscard]] State state() const override { return State::Off; }
    bool setEnabled(bool, QString* error = nullptr) override;

private:
    QString reason_;
};

/// The freedesktop.org Desktop Application Autostart Specification: a
/// .desktop file in $XDG_CONFIG_HOME/autostart.
class XdgAutostart : public AutostartService {
public:
    /// `directory` is the autostart directory itself.
    XdgAutostart(QString directory, QString executable);

    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] State state() const override;
    bool setEnabled(bool enabled, QString* error = nullptr) override;

    [[nodiscard]] QString filePath() const;
    /// The file's whole content.
    [[nodiscard]] static QString desktopEntry(const QString& executable);
    /// One Exec argument, quoted and escaped as the Desktop Entry
    /// Specification asks when it has to be.
    [[nodiscard]] static QString quoteArgument(const QString&);
    static constexpr const char* kFileName = "com.nextcloud.AlohaSocial.desktop";

private:
    QString directory_;
    QString executable_;
};

/// A value under the Run key. Constructed with the key as a QSettings so the
/// tests can hand it an INI file instead of the registry.
class RegistryAutostart : public AutostartService {
public:
    RegistryAutostart(std::unique_ptr<QSettings> runKey, QString executable);
    ~RegistryAutostart() override;

    [[nodiscard]] bool available() const override { return true; }
    [[nodiscard]] State state() const override;
    bool setEnabled(bool enabled, QString* error = nullptr) override;

    /// The value's data: the quoted path, then --background.
    [[nodiscard]] static QString command(const QString& executable);
    static constexpr const char* kValueName = "AlohaSocial";
    static constexpr const char* kRunKey =
        "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";

private:
    std::unique_ptr<QSettings> runKey_;
    QString executable_;
};

}  // namespace aloha::platform
