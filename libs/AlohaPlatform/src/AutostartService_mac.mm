// SPDX-License-Identifier: GPL-3.0-or-later
// G116 — Login Items through SMAppService.mainApp, as the Apple Mac app does
// it. Only an installed app can be a login item: a bare executable has no
// bundle to register, so it is reported unavailable instead.

#include "aloha/platform/AutostartService.h"

#include <QObject>

#import <AppKit/AppKit.h>
#import <ServiceManagement/ServiceManagement.h>

namespace aloha::platform {
namespace {

class LoginItemAutostart : public AutostartService {
public:
    [[nodiscard]] bool available() const override { return true; }

    [[nodiscard]] State state() const override
    {
        switch (SMAppService.mainAppService.status) {
        case SMAppServiceStatusEnabled:
            return State::On;
        case SMAppServiceStatusRequiresApproval:
            return State::NeedsApproval;
        default:
            return State::Off;
        }
    }

    bool setEnabled(bool enabled, QString* error) override
    {
        NSError* failure = nil;
        const BOOL ok = enabled
            ? [SMAppService.mainAppService registerAndReturnError:&failure]
            : [SMAppService.mainAppService unregisterAndReturnError:&failure];
        if (!ok && error != nullptr) {
            *error = failure != nil ? QString::fromNSString(failure.localizedDescription)
                                    : QObject::tr("macOS did not accept the change.");
        }
        return ok;
    }

    void openSystemSettings() override { [SMAppService openSystemSettingsLoginItems]; }
};

}  // namespace

std::unique_ptr<AutostartService> createLoginItemAutostart()
{
    NSBundle* bundle = NSBundle.mainBundle;
    if (bundle.bundleIdentifier.length == 0 || ![bundle.bundlePath hasSuffix:@".app"]) {
        return std::make_unique<NullAutostart>(
            QObject::tr("This copy of Aloha Social is not an installed app, so it "
                        "cannot open at login."));
    }
    return std::make_unique<LoginItemAutostart>();
}

}  // namespace aloha::platform
