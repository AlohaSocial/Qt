// SPDX-License-Identifier: GPL-3.0-or-later
#include "../app/ScreenshotCapture.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QTemporaryDir>

int main(int argc, char* argv[])
{
    QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QTemporaryDir directory;
    if (!directory.isValid()) {
        qCritical() << "Could not create screenshot test directory";
        return 1;
    }

    // Exercise the same native Qt capture helper as the installed app, but
    // delay initial exposure past the minimum settling delay.
    QQuickWindow window;
    const QColor color(QStringLiteral("#2468ac"));
    window.setColor(color);
    window.resize(640, 480);
    const QString valid = directory.filePath(QStringLiteral("valid.png"));
    const QString invalid = directory.filePath(QStringLiteral("missing/invalid.png"));

    const auto run = [&](const QString& path, int deadlineMs, bool& completed) {
        QEventLoop loop;
        QString error;
        completed = false;
        aloha::app::scheduleScreenshot(&window, path, 30, &loop,
                                      [&](QString result) {
            completed = true;
            error = std::move(result);
            loop.quit();
        }, deadlineMs);
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        loop.exec();
        return error;
    };

    bool completed = false;
    QTimer::singleShot(300, &window, &QWindow::show);
    const QString delayedError = run(valid, 2000, completed);
    const QImage image(valid);
    if (!completed || !delayedError.isEmpty() || image.isNull()
        || image.width() < 640 || image.height() < 480 || image.pixelColor(image.rect().center()) != color) {
        qCritical() << "Delayed native exposure did not produce the expected image"
                    << delayedError << image.size();
        return 1;
    }

    const QString writeError = run(invalid, 2000, completed);
    if (!completed || !writeError.startsWith(QStringLiteral("Could not save screenshot"))) {
        qCritical() << "Screenshot write failure was not reported" << writeError;
        return 1;
    }

    window.hide();
    const QString hiddenError = run(directory.filePath(QStringLiteral("hidden.png")), 300, completed);
    if (!completed || !hiddenError.startsWith(QStringLiteral("No rendered frame"))) {
        qCritical() << "Unexposed window did not stop with a diagnostic" << hiddenError;
        return 1;
    }

    qInfo() << "Native screenshot: delayed exposure, PNG pixels, write failure and timeout passed";
    return 0;
}
