// SPDX-License-Identifier: MIT
#pragma once

// 05 §9 — native on macOS via QMenuBar, in-window elsewhere, identical in
// content. 01 §7: QApplication is used rather than QGuiApplication solely so
// this produces a real macOS menu bar. No QWidget is ever shown.

#include <QObject>
#include <QString>

class QMenuBar;

namespace aloha::platform {

class MenuBar : public QObject {
    Q_OBJECT

public:
    explicit MenuBar(QObject* parent = nullptr);
    ~MenuBar() override;

    /// Builds the menu bar from ActionTable. On macOS it is parentless and
    /// becomes the application-wide bar.
    void build();
    [[nodiscard]] bool isNative() const;

Q_SIGNALS:
    /// Every item reports its ActionTable id; nothing here knows what an
    /// action does. RouteResolver and the view models decide that.
    void triggered(const QString& actionId);

private:
    QMenuBar* bar_ = nullptr;
};

}  // namespace aloha::platform
