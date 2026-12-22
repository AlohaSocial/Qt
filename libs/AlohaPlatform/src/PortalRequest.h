// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// One call to an XDG desktop portal. A portal method returns at once and
// answers later, on a Request object, after the desktop has asked the person;
// this waits for that answer and says what it was — also when there is none
// to wait for, because the portal refused the call or does not have it.

#include <QDBusConnection>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace aloha::platform {

class PortalRequest : public QObject {
    Q_OBJECT
public:
    /// `granted` is false when the person said no, the portal failed, or
    /// this desktop has no such portal.
    using Answer = std::function<void(bool granted, const QVariantMap& results)>;

    /// Calls `interface.method(arguments…, options)`. `answer` runs once, and
    /// not after `context` is gone.
    static void call(const QString& interface, const QString& method, const QVariantList& arguments,
                     QVariantMap options, QObject* context, Answer answer);

    /// Whether the desktop's portal offers `interface`, by asking for its
    /// version. Blocks for at most half a second.
    [[nodiscard]] static bool offers(const QString& interface);

    static QString token();

    static const QString kService;
    static const QString kPath;

private Q_SLOTS:
    void onResponse(uint response, const QVariantMap& results);

private:
    PortalRequest(QObject* context, Answer answer);
    void listenOn(const QString& path);
    void finish(bool granted, const QVariantMap& results);

    Answer answer_;
    QString path_;
};

}  // namespace aloha::platform
