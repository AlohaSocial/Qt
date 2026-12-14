// SPDX-License-Identifier: MIT
#pragma once

// 06 §8 — Save As (a real file dialog, and the desktop's advantage over the
// phone's Photos permission dance), Copy Link, Copy Image, Open in Browser.

#include <QObject>
#include <QUrl>

class QNetworkAccessManager;

namespace aloha::ui {

class MediaActions : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString lastMessage READ lastMessage NOTIFY lastMessageChanged)

public:
    explicit MediaActions(QNetworkAccessManager* nam, QObject* parent = nullptr);

    Q_INVOKABLE void copyLink(const QUrl&);
    Q_INVOKABLE void copyText(const QString&);
    /// Downloads and writes wherever the person chooses. The suggested name
    /// comes from the URL, because a media id is not a filename anyone wants.
    Q_INVOKABLE void saveAs(const QUrl&);

    [[nodiscard]] QString lastMessage() const { return lastMessage_; }

Q_SIGNALS:
    void lastMessageChanged();

private:
    void setMessage(const QString&);

    QNetworkAccessManager* nam_ = nullptr;
    QString lastMessage_;
};

}  // namespace aloha::ui
