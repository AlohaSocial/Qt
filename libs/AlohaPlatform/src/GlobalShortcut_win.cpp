// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/GlobalShortcut.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

#include <windows.h>

namespace aloha::platform {
namespace {

constexpr int kHotKeyId = 0xA105;

// RegisterHotKey with no window posts WM_HOTKEY to the registering thread's
// queue; Qt's event dispatcher hands such thread messages to the native
// event filters.
class WinShortcut final : public GlobalShortcut, public QAbstractNativeEventFilter {
public:
    WinShortcut() { QCoreApplication::instance()->installNativeEventFilter(this); }
    ~WinShortcut() override
    {
        setEnabled(false);
        if (QCoreApplication::instance() != nullptr) {
            QCoreApplication::instance()->removeNativeEventFilter(this);
        }
    }

    bool setEnabled(bool enabled) override
    {
        if (!enabled) {
            if (registered_) {
                UnregisterHotKey(nullptr, kHotKeyId);
                registered_ = false;
            }
            return true;
        }
        if (!registered_) {
            registered_ = RegisterHotKey(nullptr, kHotKeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'N') != 0;
        }
        return registered_;
    }
    [[nodiscard]] bool available() const override { return true; }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override
    {
        const MSG* msg = static_cast<const MSG*>(message);
        if (msg->message == WM_HOTKEY && static_cast<int>(msg->wParam) == kHotKeyId) {
            Q_EMIT activated();
            return true;
        }
        return false;
    }

private:
    bool registered_ = false;
};

}  // namespace

std::unique_ptr<GlobalShortcut> GlobalShortcut::create()
{
    return std::make_unique<WinShortcut>();
}

}  // namespace aloha::platform
