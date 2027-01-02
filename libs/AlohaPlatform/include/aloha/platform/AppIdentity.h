// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Who the app is, said once: its id, its version (the CMake project's), where
// its source lives, and how it names itself to servers. Everything that shows
// or sends one of these reads it here.

#include <QByteArray>
#include <QString>

namespace aloha::platform {

/// The Flatpak and AppStream id, the macOS bundle id and the unpackaged Windows AUMID.
inline constexpr auto kAppId = "com.nextcloud.AlohaSocial";
/// The source, the issue tracker and the releases.
inline constexpr auto kRepositoryUrl = "https://github.com/AlohaSocial/Desktop";

/// "1.0.0" — PROJECT_VERSION in the top CMakeLists.txt.
[[nodiscard]] QString appVersion();
/// "AlohaSocial/1.0.0 (Qt)": the name and the version, nothing about the
/// computer or the person.
[[nodiscard]] QByteArray userAgent();

/// Windows: the AUMID, so the task bar groups the windows as one app and
/// toasts carry its name. Before any window is shown. Elsewhere a no-op.
void claimAppIdentity();

#ifdef Q_OS_WIN
/// A Store package owns its identity; never replace it with the installer ID.
[[nodiscard]] bool hasWindowsPackageIdentity();
/// The registered package AUMID, or the legacy installer ID when unpackaged.
[[nodiscard]] QString windowsAppUserModelId();
#endif

}  // namespace aloha::platform
