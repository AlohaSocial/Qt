// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/AppIdentity.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <appmodel.h>
#include <string>
#include <shobjidl.h>
#endif

namespace aloha::platform {

QString appVersion()
{
    return QStringLiteral(ALOHA_VERSION);
}

QByteArray userAgent()
{
    return QByteArrayLiteral("AlohaSocial/" ALOHA_VERSION " (Qt)");
}

void claimAppIdentity()
{
#ifdef Q_OS_WIN
    if (hasWindowsPackageIdentity()) {
        return;
    }
    // 09 §2 — the same id the installer gives the Start menu shortcut.
    SetCurrentProcessExplicitAppUserModelID(
        reinterpret_cast<const wchar_t*>(QString::fromLatin1(kAppId).utf16()));
#endif
}

#ifdef Q_OS_WIN
bool hasWindowsPackageIdentity()
{
    UINT32 length = 0;
    return GetCurrentPackageFullName(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER;
}

QString windowsAppUserModelId()
{
    if (!hasWindowsPackageIdentity()) {
        return QString::fromLatin1(kAppId);
    }
    UINT32 length = 0;
    if (GetCurrentApplicationUserModelId(&length, nullptr) != ERROR_INSUFFICIENT_BUFFER) {
        return {};
    }
    std::wstring id(length, L'\0');
    if (GetCurrentApplicationUserModelId(&length, id.data()) != ERROR_SUCCESS) {
        return {};
    }
    return QString::fromWCharArray(id.c_str());
}
#endif

}  // namespace aloha::platform
