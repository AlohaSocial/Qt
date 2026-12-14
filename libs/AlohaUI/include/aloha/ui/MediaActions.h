// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 06 §8 — Save As (a real file dialog, and the desktop's advantage over the
// phone's Photos permission dance), Copy Link, Copy Image, Open in Browser.

#include <QObject>
#include <QUrl>

class QNetworkAccessManager;
class QQuickItem;

namespace aloha::ui {

class MediaActions : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString lastMessage READ lastMessage NOTIFY lastMessageChanged)
    /// G31 — whether "Share…" exists here: the system share sheet on macOS;
    /// absent on Windows (not built yet) and Linux (there is none).
    Q_PROPERTY(bool canShare READ canShare CONSTANT)

public:
    explicit MediaActions(QNetworkAccessManager* nam, QObject* parent = nullptr);

    Q_INVOKABLE void copyLink(const QUrl&);
    Q_INVOKABLE void copyText(const QString&);
    /// Downloads and writes wherever the person chooses. The suggested name
    /// comes from the URL, because a media id is not a filename anyone wants.
    Q_INVOKABLE void saveAs(const QUrl&);
    /// The system share sheet for a post's address, beside `anchor`. Where
    /// no sheet could be shown the link is copied instead, as the web app
    /// does, and lastMessage says so.
    Q_INVOKABLE void share(const QUrl&, QQuickItem* anchor);
    [[nodiscard]] bool canShare() const;

    [[nodiscard]] QString lastMessage() const { return lastMessage_; }

Q_SIGNALS:
    void lastMessageChanged();

private:
    void setMessage(const QString&);

    QNetworkAccessManager* nam_ = nullptr;
    QString lastMessage_;
};

}  // namespace aloha::ui
