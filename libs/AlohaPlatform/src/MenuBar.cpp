// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/MenuBar.h"

#include "aloha/platform/ActionTable.h"

#include <QAction>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QVariantMap>
#include <QWindow>

namespace aloha::platform {
namespace {

/// 05 §9 — the standard roles must be set explicitly. Qt's heuristic
/// placement by menu-item title is locale-dependent and wrong in translation,
/// so About, Settings and Quit end up in the wrong place in every language
/// but English.
QAction::MenuRole roleFor(const QString& id)
{
    if (id == QLatin1String("app.about")) {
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

QStringList MenuBar::menus() const
{
    return ActionTable::menus();
}

void MenuBar::build()
{
    if (bar_ != nullptr) {
        return;
    }
    // Parentless: on macOS this becomes the application menu bar rather than
    // a bar inside a window.
    bar_ = new QMenuBar(nullptr);
#ifndef Q_OS_MACOS
    // Elsewhere nobody shows this widget. Plasma's global menu would make it
    // call itself native, though a bar without a window is never handed to
    // the panel, and there would be no menu at all: the window's own MenuBar
    // is the one that goes there.
    bar_->setNativeMenuBar(false);
#endif
    // Its shortcuts would only compete with the in-window bar's, which owns
    // them there.
    const bool native = bar_->isNativeMenuBar();

    for (const QString& menuName : ActionTable::menus()) {
        QMenu* menu = bar_->addMenu(ActionTable::menuTitle(menuName));
        for (const ActionSpec& spec : ActionTable::forMenu(menuName)) {
            if (spec.separatorBefore) {
                menu->addSeparator();
            }
            QAction* action = menu->addAction(spec.title);
            if (native && !spec.shortcut.isEmpty()) {
                action->setShortcut(spec.shortcut);
                action->setShortcutContext(Qt::ApplicationShortcut);
            }
            action->setMenuRole(roleFor(spec.id));
            action->setEnabled(isEnabled(spec.id));
            const QString id = spec.id;
            connect(action, &QAction::triggered, this, [this, id] { trigger(id); });
            actions_.insert(id, action);
        }
    }
}

QString MenuBar::menuTitle(const QString& menu) const
{
    return ActionTable::menuTitle(menu);
}

QVariantList MenuBar::entries(const QString& menu) const
{
    QVariantList out;
    for (const ActionSpec& spec : ActionTable::forMenu(menu)) {
        out.append(QVariantMap{
            {QStringLiteral("id"), spec.id},
            {QStringLiteral("title"), spec.title},
            {QStringLiteral("shortcut"),
             isNative() ? QString() : spec.shortcut.toString(QKeySequence::PortableText)},
            {QStringLiteral("separator"), spec.separatorBefore},
            {QStringLiteral("enabled"), isEnabled(spec.id)},
        });
    }
    return out;
}

void MenuBar::trigger(const QString& actionId)
{
    if (!isEnabled(actionId)) {
        return;
    }
    Q_EMIT triggered(actionId);
}

void MenuBar::setEnabled(const QString& actionId, bool enabled)
{
    if (isEnabled(actionId) == enabled) {
        return;
    }
    enabled_.insert(actionId, enabled);
    if (QAction* action = actions_.value(actionId)) {
        action->setEnabled(enabled);
    }
    ++revision_;
    Q_EMIT revisionChanged();
}

bool MenuBar::isEnabled(const QString& actionId) const
{
    return enabled_.value(actionId, true);
}

bool MenuBar::performStandardAction(const QString& actionId)
{
    // Text editing goes to whatever has focus. QML's TextField and TextArea
    // expose these as invokable methods; anything else simply has none, and
    // the key does what it would have done without a menu.
    static const QHash<QString, const char*> editing{
        {QStringLiteral("edit.undo"), "undo"},   {QStringLiteral("edit.redo"), "redo"},
        {QStringLiteral("edit.cut"), "cut"},     {QStringLiteral("edit.copy"), "copy"},
        {QStringLiteral("edit.paste"), "paste"}, {QStringLiteral("edit.selectAll"), "selectAll"},
    };
    if (const auto it = editing.constFind(actionId); it != editing.constEnd()) {
        QObject* focus = QGuiApplication::focusObject();
        if (focus != nullptr
            && focus->metaObject()->indexOfMethod(
                   QMetaObject::normalizedSignature((QByteArray(*it) + "()").constData()))
                   >= 0) {
            QMetaObject::invokeMethod(focus, *it);
        }
        return true;
    }
    QWindow* window = QGuiApplication::focusWindow();
    if (actionId == QLatin1String("file.close")) {
        if (window != nullptr) {
            window->close();
        }
        return true;
    }
    if (actionId == QLatin1String("window.minimise")) {
        if (window != nullptr) {
            window->showMinimized();
        }
        return true;
    }
    if (actionId == QLatin1String("window.zoom")) {
        if (window != nullptr) {
            if (window->visibility() == QWindow::Maximized) {
                window->showNormal();
            } else {
                window->showMaximized();
            }
        }
        return true;
    }
    if (actionId == QLatin1String("app.quit")) {
        QCoreApplication::quit();
        return true;
    }
    return false;
}

}  // namespace aloha::platform
