// SPDX-License-Identifier: MIT
#include "aloha/platform/MenuBar.h"

#include "aloha/platform/ActionTable.h"

#include <QAction>
#include <QMenu>
#include <QMenuBar>

namespace aloha::platform {
namespace {

/// 05 §9 — the standard roles must be set explicitly. Qt's heuristic
/// placement by menu-item title is locale-dependent and wrong in translation,
/// so About, Settings and Quit end up in the wrong place in every language
/// but English.
QAction::MenuRole roleFor(const QString& id)
{
    if (id == QLatin1String("help.aboutServer")) {
        return QAction::AboutRole;
    }
    if (id == QLatin1String("app.settings")) {
        return QAction::PreferencesRole;
    }
    if (id == QLatin1String("app.quit")) {
        return QAction::QuitRole;
    }
    return QAction::NoRole;
}

}  // namespace

MenuBar::MenuBar(QObject* parent) : QObject(parent) {}

MenuBar::~MenuBar()
{
    delete bar_;
}

bool MenuBar::isNative() const
{
    return bar_ != nullptr && bar_->isNativeMenuBar();
}

void MenuBar::build()
{
    if (bar_ != nullptr) {
        return;
    }
    // Parentless: on macOS this becomes the application menu bar rather than
    // a bar inside a window.
    bar_ = new QMenuBar(nullptr);

    for (const QString& menuName : ActionTable::menus()) {
        QMenu* menu = bar_->addMenu(menuName);
        for (const ActionSpec& spec : ActionTable::forMenu(menuName)) {
            if (spec.separatorBefore) {
                menu->addSeparator();
            }
            QAction* action = menu->addAction(spec.title);
            if (!spec.shortcut.isEmpty()) {
                action->setShortcut(spec.shortcut);
                action->setShortcutContext(Qt::ApplicationShortcut);
            }
            action->setMenuRole(roleFor(spec.id));
            const QString id = spec.id;
            connect(action, &QAction::triggered, this,
                    [this, id] { Q_EMIT triggered(id); });
        }
    }

    // Settings and Quit carry roles that move them into the application menu
    // on macOS; on Windows and Linux they stay where they are put.
    QMenu* file = bar_->findChild<QMenu*>();
    Q_UNUSED(file)
}

}  // namespace aloha::platform
