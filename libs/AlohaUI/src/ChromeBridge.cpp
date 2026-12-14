// SPDX-License-Identifier: MIT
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
    if (metrics_.vibrantSidebar) {
        window->setColor(Qt::transparent);
    }
    platform::WindowChrome::instance().apply(window, window->color());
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
