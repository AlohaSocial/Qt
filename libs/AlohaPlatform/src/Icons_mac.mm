// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §3 — SF Symbols, drawn into a bitmap (no window needed).
#include "aloha/platform/Icons.h"

#import <AppKit/AppKit.h>

namespace aloha::platform {
namespace {

class MacIcons final : public IconRenderer {
public:
    [[nodiscard]] QImage render(const IconSpec& spec, int pixels) const override
    {
        if (spec.sfSymbol.isEmpty() || pixels <= 0) {
            return {};
        }
        @autoreleasepool {
            NSImage* symbol = [NSImage imageWithSystemSymbolName:spec.sfSymbol.toNSString()
                                        accessibilityDescription:nil];
            if (symbol == nil) {
                return {};
            }
            NSImageSymbolConfiguration* config = [NSImageSymbolConfiguration
                configurationWithPointSize:pixels * 0.78
                                    weight:NSFontWeightRegular
                                     scale:NSImageSymbolScaleMedium];
            symbol = [symbol imageWithSymbolConfiguration:config];
            QImage out(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
            out.fill(Qt::transparent);
            CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
            CGContextRef context = CGBitmapContextCreate(
                out.bits(), static_cast<size_t>(pixels), static_cast<size_t>(pixels), 8,
                static_cast<size_t>(out.bytesPerLine()), space,
                kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
            CGColorSpaceRelease(space);
            if (context == nullptr) {
                return {};
            }
            NSGraphicsContext* graphics = [NSGraphicsContext graphicsContextWithCGContext:context
                                                                                  flipped:NO];
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:graphics];
            const NSSize size = symbol.size;
            const CGFloat scale = std::min(pixels / size.width, pixels / size.height);
            const NSRect target = NSMakeRect((pixels - size.width * scale) / 2,
                                             (pixels - size.height * scale) / 2,
                                             size.width * scale, size.height * scale);
            [symbol drawInRect:target fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver fraction:1.0];
            [NSGraphicsContext restoreGraphicsState];
            CGContextRelease(context);
            return toTemplate(out);
        }
    }
};

}  // namespace

const IconRenderer& IconRenderer::instance()
{
    static MacIcons icons;
    return icons;
}

}  // namespace aloha::platform
