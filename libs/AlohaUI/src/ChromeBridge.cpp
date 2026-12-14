// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ChromeBridge.h"

#include "aloha/platform/ActionTable.h"

#include <QQuickWindow>
#include <QVariantMap>

namespace aloha::ui {

ChromeBridge::ChromeBridge(QObject* parent)
    : QObject(parent), metrics_(platform::WindowChrome::instance().metrics())
{
}

void ChromeBridge::applyTo(QQuickWindow* window)
{
    if (window == nullptr) {
        return;
    }
    // A header-bar window rounds its own corners, so what lies outside
    // them must be clear.
    if (metrics_.vibrantSidebar || look_.headerBar) {
        window->setColor(Qt::transparent);
    }
    platform::WindowChrome::instance().apply(window, window->color());
}

void ChromeBridge::setLook(const platform::LookChoice& look, platform::SystemAppearance* system)
{
    look_ = look;
    system_ = system;
    // A look shown away from its own platform (ALOHA_LOOK, previews) wears
    // that look's metrics, not the host's.
    if (look_.look != QLatin1String("mac")) {
        const platform::ChromeMetrics host = metrics_;
        metrics_ = platform::lookMetrics(look_.look, look_.headerBar);
        metrics_.primaryModifier = host.primaryModifier;
    }
}

void ChromeBridge::setDark(QQuickWindow* window, bool dark)
{
    if (window != nullptr) {
        platform::WindowChrome::instance().setDark(window, dark);
    }
}

QVariantList ChromeBridge::shortcuts() const
{
    QVariantList out;
    for (const platform::ActionSpec& spec : platform::ActionTable::all()) {
        if (spec.shortcut.isEmpty() && spec.listKey.isEmpty()) {
            continue;
        }
        QVariantMap row;
        row[QStringLiteral("title")] = spec.title;
        row[QStringLiteral("menu")]  = spec.menu;
        row[QStringLiteral("keys")]  =
            spec.shortcut.isEmpty()
                ? spec.listKey
                : spec.shortcut.toString(QKeySequence::NativeText);
        row[QStringLiteral("listOnly")] = spec.shortcut.isEmpty();
        out.append(row);
    }
    return out;
}

}  // namespace aloha::ui
