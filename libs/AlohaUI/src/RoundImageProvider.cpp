// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/RoundImageProvider.h"

#include "aloha/models/SafeText.h"

#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QQuickTextureFactory>
#include <QUrl>

namespace aloha::ui {
namespace {

class RoundResponse final : public QQuickImageResponse {
public:
    RoundResponse(QNetworkAccessManager* nam, const QUrl& url, int side) : side_(side)
    {
        // The web, or a picture on this computer; never a file: address that
        // names another host.
        if (nam == nullptr
            || !(models::isWebUrl(url) || (url.isLocalFile() && url.host().isEmpty()))) {
            QMetaObject::invokeMethod(this, &QQuickImageResponse::finished, Qt::QueuedConnection);
            return;
        }
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        reply_ = nam->get(request);
        connect(reply_, &QNetworkReply::finished, this, [this] {
            if (reply_->error() == QNetworkReply::NoError) {
                QImageReader reader(reply_);
                reader.setAutoTransform(true);
                image_ = RoundImageProvider::roundCrop(reader.read(), side_);
            } else {
                error_ = reply_->errorString();
            }
            reply_->deleteLater();
            reply_ = nullptr;
            Q_EMIT finished();
        });
    }
    ~RoundResponse() override
    {
        // Disconnected first: abort() ends in finished(), whose handler
        // forgets the reply and would announce a picture nobody waits for.
        if (QNetworkReply* reply = reply_.data()) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    }
    QQuickTextureFactory* textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(image_);
    }
    QString errorString() const override { return error_; }
    void cancel() override
    {
        if (reply_ != nullptr) {
            reply_->abort();
        }
    }

private:
    int side_;
    QPointer<QNetworkReply> reply_;
    QImage image_;
    QString error_;
};

}  // namespace

RoundImageProvider::RoundImageProvider(std::function<QNetworkAccessManager*()> network)
    : network_(std::move(network))
{
}

QQuickImageResponse* RoundImageProvider::requestImageResponse(const QString& id, const QSize& requestedSize)
{
    const int side = std::max(16, std::max(requestedSize.width(), requestedSize.height()));
    return new RoundResponse(network_ ? network_() : nullptr, QUrl(QUrl::fromPercentEncoding(id.toUtf8())), side);
}

QImage RoundImageProvider::roundCrop(const QImage& image, int side)
{
    if (image.isNull() || side <= 0) {
        return {};
    }
    const QImage cover = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(QRectF(0, 0, side, side));
    painter.setClipPath(circle);
    painter.drawImage(QPointF((side - cover.width()) / 2.0, (side - cover.height()) / 2.0), cover);
    return out;
}

}  // namespace aloha::ui
