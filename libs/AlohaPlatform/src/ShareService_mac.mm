// SPDX-License-Identifier: GPL-3.0-or-later
// G31 — "Share…" through NSSharingServicePicker, anchored beside the menu
// item's button, as every Mac app's share button is.

#include "aloha/platform/ShareService.h"

#include <QGuiApplication>
#include <QWindow>

#import <AppKit/AppKit.h>

namespace aloha::platform {
namespace {

/// The picker shown last. AppKit does not promise to keep a picker alive
/// while its menu is up, so it is held here until the next one replaces it.
NSSharingServicePicker* currentPicker = nil;

}  // namespace

bool ShareService::available()
{
    return true;
}

bool ShareService::share(QWindow* window, const QUrl& url, const QRect& anchor)
{
    // winId() is an NSView only under the Cocoa platform plugin; under
    // offscreen or minimal it is something else entirely.
    if (window == nullptr || !url.isValid()
        || QGuiApplication::platformName() != QLatin1String("cocoa")) {
        return false;
    }
    NSView* view = (__bridge NSView*)reinterpret_cast<void*>(window->winId());
    if (view == nil || view.window == nil) {
        return false;
    }
    NSURL* address = url.toNSURL();
    if (address == nil) {
        return false;
    }
    currentPicker = [[NSSharingServicePicker alloc] initWithItems:@[ address ]];
    // Qt's content view is flipped, so window coordinates are view
    // coordinates as they stand.
    const NSRect rect = NSMakeRect(anchor.x(), anchor.y(), std::max(1, anchor.width()),
                                   std::max(1, anchor.height()));
    [currentPicker showRelativeToRect:rect ofView:view preferredEdge:NSRectEdgeMinY];
    return true;
}

}  // namespace aloha::platform
