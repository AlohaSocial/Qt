// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/GlobalShortcut.h"

#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>

namespace {
std::function<void(const QString&)> g_receive;
}

// macOS Services — Info.plist names this object's postToAloha: message.
@interface AlohaServicesProvider : NSObject
- (void)postToAloha:(NSPasteboard*)pboard userData:(NSString*)userData error:(NSString**)error;
@end

@implementation AlohaServicesProvider
- (void)postToAloha:(NSPasteboard*)pboard userData:(NSString*)userData error:(NSString**)error
{
    (void)userData;
    NSString* text = [pboard stringForType:NSPasteboardTypeString];
    if (text == nil) {
        text = [pboard stringForType:NSPasteboardTypeURL];
    }
    if (text == nil) {
        if (error != nullptr) {
            *error = @"There was no text to post.";
        }
        return;
    }
    if (g_receive) {
        g_receive(QString::fromNSString(text));
    }
}
@end

namespace aloha::platform {
namespace {

constexpr UInt32 kSignature = 'ALOH';

class MacShortcut final : public GlobalShortcut {
public:
    MacShortcut()
    {
        EventTypeSpec spec{kEventClassKeyboard, kEventHotKeyPressed};
        InstallApplicationEventHandler(&MacShortcut::onHotKey, 1, &spec, this, &handler_);
    }
    ~MacShortcut() override
    {
        setEnabled(false);
        if (handler_ != nullptr) {
            RemoveEventHandler(handler_);
        }
    }

    bool setEnabled(bool enabled) override
    {
        if (!enabled) {
            if (hotKey_ != nullptr) {
                UnregisterEventHotKey(hotKey_);
                hotKey_ = nullptr;
            }
            return true;
        }
        if (hotKey_ != nullptr) {
            return true;
        }
        const EventHotKeyID id{kSignature, 1};
        return RegisterEventHotKey(kVK_ANSI_N, controlKey | optionKey, id,
                                   GetApplicationEventTarget(), 0, &hotKey_) == noErr;
    }
    [[nodiscard]] bool available() const override { return true; }

private:
    static OSStatus onHotKey(EventHandlerCallRef, EventRef event, void* self)
    {
        EventHotKeyID id{};
        GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                          sizeof(id), nullptr, &id);
        if (id.signature == kSignature) {
            Q_EMIT static_cast<MacShortcut*>(self)->activated();
            return noErr;
        }
        return eventNotHandledErr;
    }

    EventHandlerRef handler_ = nullptr;
    EventHotKeyRef hotKey_ = nullptr;
};

}  // namespace

std::unique_ptr<GlobalShortcut> GlobalShortcut::create()
{
    return std::make_unique<MacShortcut>();
}

void GlobalShortcut::installTextService(std::function<void(const QString&)> receive)
{
    static AlohaServicesProvider* provider = [[AlohaServicesProvider alloc] init];
    g_receive = std::move(receive);
    [NSApp setServicesProvider:provider];
    NSUpdateDynamicServices();
}

}  // namespace aloha::platform
