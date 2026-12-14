// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §2 — the macOS chrome: unified title bar with the toolbar merged into the
// title area, content running under it, and NSVisualEffectView-weight vibrancy
// behind the sidebar.

#include <QGuiApplication>
#include "aloha/platform/WindowChrome.h"

#include <QColor>
#include <QLoggingCategory>
#include <QWindow>

#import <AppKit/AppKit.h>

Q_LOGGING_CATEGORY(lcChrome, "aloha.platform.chrome")

namespace aloha::platform {
namespace {

NSWindow* nativeWindow(QWindow* window)
{
    // Only the cocoa platform has an NSView behind winId(): offscreen (CI,
    // the screen tour) hands out a plain number.
    if (window == nullptr || QGuiApplication::platformName() != QLatin1String("cocoa")) {
        return nil;
    }
    // QWindow::winId() is the NSView on macOS, not the NSWindow. ARC forbids
    // a plain cast from an integer, so the bridge is explicit and unretained:
    // the view is owned by AppKit and this borrows it for the call.
    NSView* view = (__bridge NSView*)reinterpret_cast<void*>(window->winId());
    return view != nil ? [view window] : nil;
}

class MacChrome final : public WindowChrome {
public:
    void apply(QWindow* window, const QColor& ground) override
    {
        NSWindow* native = nativeWindow(window);
        if (native == nil) {
            return;
        }

        // Two different title-bar treatments, because they need different
        // things underneath them.
        //
        // WITHOUT vibrancy the window is opaque, so the title bar is made
        // transparent and the window's own background colour fills it: the
        // bar and the content read as one continuous surface, which is the
        // Xcode look.
        //
        // WITH vibrancy the window background is clear, so the title bar has
        // nothing to paint and disappears entirely, taking the traffic
        // lights' backdrop with it. The content view is therefore extended
        // under the title bar so the material fills it — the Mail look. That
        // is handled below, once the effect view exists.
        native.titleVisibility = NSWindowTitleHidden;
        if (!vibrancyRequested()) {
            native.titlebarAppearsTransparent = YES;
        }

        if (ground.isValid() && !vibrancyRequested()) {
            // QColor's channel accessors are float and CGFloat is double;
            // the promotion is written out because CI builds with
            // -Wdouble-promotion as an error.
            native.backgroundColor =
                [NSColor colorWithSRGBRed:static_cast<CGFloat>(ground.redF())
                                    green:static_cast<CGFloat>(ground.greenF())
                                     blue:static_cast<CGFloat>(ground.blueF())
                                    alpha:1.0];
        }

        if (!vibrancyRequested()) {
            return;
        }

        // Vibrancy. The NSWindow's contentView *is* Qt's QNSView, so adding
        // the effect view as a subview puts it on top of everything Qt draws,
        // which is the opposite of what is wanted. The material has to be
        // BEHIND Qt's view, so the effect view becomes the content view and
        // Qt's view is reparented into it.
        NSView* qtView = native.contentView;
        if (qtView == nil
            || [qtView isKindOfClass:[NSVisualEffectView class]]) {
            return;   // already applied
        }

        native.opaque = NO;
        native.backgroundColor = [NSColor clearColor];

        // The title bar is drawn from the window's backgroundColor, which is
        // now clear — so without this it has nothing to paint and disappears,
        // taking the traffic lights' backdrop with it. Letting the content
        // view span the full height puts the material behind the title bar
        // instead, which is what Mail and Notes do.
        native.styleMask |= NSWindowStyleMaskFullSizeContentView;
        native.titlebarAppearsTransparent = YES;

        NSVisualEffectView* effect =
            [[NSVisualEffectView alloc] initWithFrame:qtView.frame];
        effect.material = NSVisualEffectMaterialSidebar;
        effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
        effect.state = NSVisualEffectStateFollowsWindowActiveState;
        effect.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

        native.contentView = effect;
        qtView.frame = effect.bounds;
        qtView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [effect addSubview:qtView];

        // Qt's own view must not paint an opaque ground of its own, or the
        // material behind it is never seen.
        qtView.wantsLayer = YES;
        qtView.layer.opaque = NO;
        qtView.layer.backgroundColor = [NSColor clearColor].CGColor;

        qCInfo(lcChrome, "appearance: app=%s window=%s effectView=%s",
               NSApp.effectiveAppearance.name.UTF8String,
               native.effectiveAppearance.name.UTF8String,
               effect.effectiveAppearance.name.UTF8String);
        qCInfo(lcChrome,
               "vibrancy: contentView=%s  qtView.superview=%s  "
               "window.opaque=%s  qtLayer.opaque=%s",
               native.contentView.className.UTF8String,
               qtView.superview ? qtView.superview.className.UTF8String : "(nil)",
               native.opaque ? "YES" : "NO",
               (qtView.layer && qtView.layer.opaque) ? "YES" : "NO");
    }

    /// On by default. Three things had to be true together, and each was
    /// wrong once:
    ///
    /// 1. The surface format needs an alpha channel, requested before any
    ///    window exists — without it the window composites against black.
    /// 2. The effect view must be the window's `contentView` with Qt's view
    ///    reparented into it. Adding it as a subview of Qt's view puts the
    ///    material in *front* of everything Qt draws.
    /// 3. Translucent fills must be premultiplied by the QML. Qt hands
    ///    CoreAnimation straight alpha, which reads it as `src + dst*(1-a)`
    ///    and saturates bright fills to white — measured: the sidebar's
    ///    11%-white selection reached the framebuffer correctly as
    ///    (255,255,255,28) and still composited as an opaque box, while
    ///    darker fills looked about right. `Theme.translucent()` premultiplies
    ///    and is identity when vibrancy is off.
    ///
    /// ALOHA_VIBRANCY=0 turns it off. See 05 §2 and 14 §7.
    [[nodiscard]] static bool vibrancyRequested()
    {
        return qEnvironmentVariableIsSet("ALOHA_VIBRANCY")
                   ? qEnvironmentVariableIntValue("ALOHA_VIBRANCY") != 0
                   : true;
    }

    [[nodiscard]] ChromeMetrics metrics() const override
    {
        ChromeMetrics m;
        // With vibrancy the content runs under the title bar, so the sidebar
        // has to clear the traffic lights — they sit at roughly (20, 20) and
        // are 14 pt tall. Without it Qt reserves the title bar itself and
        // nothing needs insetting.
        m.titleBarInset = vibrancyRequested() ? 30 : 0;
        m.contentUnderTitleBar = vibrancyRequested();
        m.vibrantSidebar = vibrancyRequested();
        m.cornerRadius = 6;
        m.toolbarHeight = 52;
        m.primaryModifier = QStringLiteral("⌘");
        return m;
    }
};

}  // namespace

WindowChrome& WindowChrome::instance()
{
    static MacChrome chrome;
    return chrome;
}

}  // namespace aloha::platform
