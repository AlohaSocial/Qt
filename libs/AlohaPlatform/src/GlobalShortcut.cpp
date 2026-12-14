// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/GlobalShortcut.h"

namespace aloha::platform {

QString GlobalShortcut::keyText() const
{
#ifdef Q_OS_MACOS
    return QStringLiteral("⌃⌥N");
#else
    return QStringLiteral("Ctrl+Alt+N");
#endif
}

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN) && !(defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID))
namespace {
class NullShortcut final : public GlobalShortcut {
public:
    bool setEnabled(bool) override { return false; }
    [[nodiscard]] bool available() const override { return false; }
};
}  // namespace

std::unique_ptr<GlobalShortcut> GlobalShortcut::create()
{
    return std::make_unique<NullShortcut>();
}
#endif

#ifndef Q_OS_MACOS
void GlobalShortcut::installTextService(std::function<void(const QString&)>)
{
}
#endif

}  // namespace aloha::platform
