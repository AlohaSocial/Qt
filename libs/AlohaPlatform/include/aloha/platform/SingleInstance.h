// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G08, 09 §8 — one Aloha Social per person. A second launch (a link
// clicked in the browser, `alohasocial --compose`, a file opened with it)
// hands its arguments to the one already running and exits.

#include <QLocalServer>
#include <QObject>
#include <QStringList>

namespace aloha::platform {

class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString& key, QObject* parent = nullptr);
    /// True when another instance took the arguments: this one should exit.
    bool forwardToRunning(const QStringList& arguments, int timeoutMs = 500);
    /// Becomes the instance that receives later launches.
    bool listen();

Q_SIGNALS:
    void received(const QStringList& arguments);

private:
    QString name_;
    QLocalServer server_;
};

}  // namespace aloha::platform
