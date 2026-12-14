// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §9 — native on macOS via QMenuBar, in-window elsewhere, identical in
// content. 01 §7: QApplication is used rather than QGuiApplication solely so
// this produces a real macOS menu bar. No QWidget is ever shown.
//
// Elsewhere the QMenuBar would be a widget nobody shows, so the shell draws
// the same menus in the window from menus() / entries(), and calls trigger().
// Either way every item reports its ActionTable id through triggered().

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>

class QAction;
class QMenuBar;

namespace aloha::platform {

class MenuBar : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool native READ isNative CONSTANT)
    Q_PROPERTY(QStringList menus READ menus CONSTANT)
    /// Bumped whenever an item's enabled state changes, so the in-window
    /// menus can re-read entries().
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    explicit MenuBar(QObject* parent = nullptr);
    ~MenuBar() override;

    /// Builds the menu bar from ActionTable's visible items. On macOS it is
    /// parentless and becomes the application-wide bar.
    void build();
    [[nodiscard]] bool isNative() const;
    [[nodiscard]] QStringList menus() const;
    [[nodiscard]] int revision() const { return revision_; }

    /// One menu's items for the in-window bar: {id, title, shortcut,
    /// separator, enabled}. The shortcut is the portable text a QML
    /// Action takes; it is empty where the native bar owns the key.
    Q_INVOKABLE [[nodiscard]] QVariantList entries(const QString& menu) const;
    Q_INVOKABLE [[nodiscard]] QString menuTitle(const QString& menu) const;
    Q_INVOKABLE void trigger(const QString& actionId);

    void setEnabled(const QString& actionId, bool enabled);
    Q_INVOKABLE [[nodiscard]] bool isEnabled(const QString& actionId) const;

    /// The items that need no view model: the text-editing ones (sent to the
    /// focused text field), closing, minimising and zooming the focused
    /// window, and quitting. Returns false for anything else.
    static bool performStandardAction(const QString& actionId);

Q_SIGNALS:
    /// Every item reports its ActionTable id; nothing here knows what an
    /// action does. The session and the shell decide that.
    void triggered(const QString& actionId);
    void revisionChanged();

private:
    QMenuBar* bar_ = nullptr;
    QHash<QString, QAction*> actions_;
    QHash<QString, bool> enabled_;
    int revision_ = 0;
};

}  // namespace aloha::platform
