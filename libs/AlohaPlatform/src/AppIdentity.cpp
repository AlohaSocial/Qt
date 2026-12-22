// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/AppIdentity.h"

#ifdef Q_OS_WIN
#include <windows.h>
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
    // 09 §2 — the same id the installer gives the Start menu shortcut.
    SetCurrentProcessExplicitAppUserModelID(
        reinterpret_cast<const wchar_t*>(QString::fromLatin1(kAppId).utf16()));
#endif
}

}  // namespace aloha::platform
