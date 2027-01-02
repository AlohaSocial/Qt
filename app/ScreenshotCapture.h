// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QImageWriter>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>

#include <functional>
#include <utility>

namespace aloha::app {

// Screenshot tooling only. Preserve the tour's minimum settling delay,
// then allow a bounded time for a slow or re-exposed native window to
// deliver a real framebuffer. An empty error indicates a saved image.
inline void scheduleScreenshot(QQuickWindow* window, const QString& path, int settleMs,
                               QObject* context, std::function<void(QString)> completed,
                               int readinessTimeoutMs = 10000)
{
    auto* timer = new QTimer(context);
    timer->setSingleShot(true);
    QElapsedTimer clock;
    clock.start();
    QObject::connect(timer, &QTimer::timeout, context,
                     [timer, window = QPointer<QQuickWindow>{window}, path, settleMs, clock,
                      readinessTimeoutMs, completed = std::move(completed)] {
        const auto finish = [&](const QString& error) {
            timer->deleteLater();
            completed(error);
        };
        if (!window) {
            finish(QStringLiteral("Screenshot window was destroyed before capture"));
            return;
        }

        if (window->isExposed()) {
            const QImage frame = window->grabWindow();
            if (!frame.isNull()) {
                QImageWriter writer(path);
                if (!writer.write(frame)) {
                    finish(QStringLiteral("Could not save screenshot %1: %2")
                               .arg(path, writer.errorString()));
                    return;
                }
                finish({});
                return;
            }
            window->requestUpdate();
        }

        if (clock.elapsed() >= static_cast<qint64>(settleMs) + readinessTimeoutMs) {
            finish(QStringLiteral("No rendered frame for screenshot %1 "
                                  "(visible=%2, exposed=%3, size=%4x%5, graphics API=%6)")
                       .arg(path)
                       .arg(window->isVisible())
                       .arg(window->isExposed())
                       .arg(window->width())
                       .arg(window->height())
                       .arg(static_cast<int>(window->rendererInterface()->graphicsApi())));
            return;
        }
        timer->start(100);
    });
    timer->start(settleMs);
}

}  // namespace aloha::app
