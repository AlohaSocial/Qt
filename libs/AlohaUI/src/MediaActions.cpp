// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/MediaActions.h"

#include "aloha/platform/ShareService.h"

#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSaveFile>
#include <QStandardPaths>

namespace aloha::ui {

MediaActions::MediaActions(QNetworkAccessManager* nam, QObject* parent)
    : QObject(parent), nam_(nam)
{
}

void MediaActions::setMessage(const QString& message)
{
    lastMessage_ = message;
    Q_EMIT lastMessageChanged();
}

void MediaActions::copyLink(const QUrl& url)
{
    QGuiApplication::clipboard()->setText(url.toString());
    setMessage(tr("Link copied"));
}

void MediaActions::copyText(const QString& text)
{
    QGuiApplication::clipboard()->setText(text);
    setMessage(tr("Copied"));
}

bool MediaActions::canShare() const
{
    return platform::ShareService::available();
}

void MediaActions::share(const QUrl& url, QQuickItem* anchor)
{
    if (!url.isValid()) {
        return;
    }
    QRect rect;
    QWindow* window = nullptr;
    if (anchor != nullptr) {
        window = anchor->window();
        rect = anchor->mapRectToScene(QRectF(0, 0, anchor->width(), anchor->height()))
                   .toAlignedRect();
    }
    if (!platform::ShareService::share(window, url, rect)) {
        copyLink(url);
    }
}

void MediaActions::saveAs(const QUrl& url)
{
    if (nam_ == nullptr || !url.isValid()) {
        return;
    }
    const QString suggested = QFileInfo(url.path()).fileName();
    const QString directory =
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);

    const QString target = QFileDialog::getSaveFileName(
        nullptr, tr("Save media"),
        directory + u'/' + (suggested.isEmpty() ? QStringLiteral("media") : suggested));
    if (target.isEmpty()) {
        return;   // cancelled, which is not a failure
    }

    setMessage(tr("Saving…"));
    QNetworkReply* reply = nam_->get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, target] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            setMessage(tr("Couldn't download that: %1").arg(reply->errorString()));
            return;
        }
        // QSaveFile so a failed write leaves the previous file intact rather
        // than a truncated one.
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly)) {
            setMessage(tr("Couldn't write there."));
            return;
        }
        file.write(reply->readAll());
        setMessage(file.commit() ? tr("Saved") : tr("Couldn't write there."));
    });
}

}  // namespace aloha::ui
