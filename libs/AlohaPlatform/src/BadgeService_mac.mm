// SPDX-License-Identifier: GPL-3.0-or-later
// G114 — the Dock tile's badge and the Dock menu (New Post, Activities), as
// the Apple Mac app has them. A process without NSApp (a console test) gets
// a badge that is only remembered.

#include "aloha/platform/BadgeService.h"

#include <QAction>
#include <QApplication>
#include <QMenu>

#import <AppKit/AppKit.h>

namespace aloha::platform {
namespace {

class DockBadge : public BadgeService {
public:
    ~DockBadge() override { delete menu_; }

    void setCount(int count) override
    {
        count_ = count;
        if (NSApp == nil) {
            return;
        }
        const QString text = label(count);
        NSApp.dockTile.badgeLabel = text.isEmpty() ? nil : text.toNSString();
    }
    [[nodiscard]] int count() const override { return count_; }

    void setMenu(const QList<MenuItem>& items) override
    {
        if (menu_ == nullptr) {
            menu_ = new QMenu();
        }
        menu_->clear();
        for (const MenuItem& item : items) {
            QAction* action = menu_->addAction(item.title);
            const QString id = item.id;
            QObject::connect(action, &QAction::triggered, this,
                             [this, id] { Q_EMIT menuTriggered(id); });
        }
        menu_->setAsDockMenu();
    }

private:
    QMenu* menu_ = nullptr;
    int count_ = 0;
};

}  // namespace

std::unique_ptr<BadgeService> BadgeService::create()
{
    if (qobject_cast<QApplication*>(QCoreApplication::instance()) == nullptr) {
        return std::make_unique<NullBadgeService>();
    }
    return std::make_unique<DockBadge>();
}

}  // namespace aloha::platform
