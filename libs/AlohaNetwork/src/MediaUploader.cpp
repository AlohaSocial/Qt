// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/MediaUploader.h"

#include "aloha/network/NetworkManager.h"

#include "aloha/models/Instance.h"
#include "aloha/network/ApiClient.h"
#include "aloha/platform/AppIdentity.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHttpMultiPart>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <algorithm>

namespace aloha::network {
namespace {

/// Marks a reply the person cancelled, apart from one that timed out.
constexpr auto kAskedToStop = "alohaAskedToStop";

/// 07 §4 — a 202 is polled, not spun on: at widening intervals up to half a
/// minute, and for as long as the server takes. A long video on a small
/// server takes many minutes.
constexpr int kFirstPollDelayMs = 1500;
constexpr int kMaxPollDelayMs   = 30000;

/// A file name inside a quoted header value, as browsers write it.
QByteArray headerFileName(QString name)
{
    name.replace(u'"', QLatin1String("%22"))
        .replace(u'\r', QLatin1String("%0D"))
        .replace(u'\n', QLatin1String("%0A"));
    return name.toUtf8();
}

QString whyOf(const ApiError& e)
{
    return e.serverMessage.isEmpty() ? e.toString() : e.serverMessage;
}

QString humanSize(qint64 bytes)
{
    if (bytes >= 1024LL * 1024) {
        return QStringLiteral("%1 MB").arg(
            QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0), 'f', 1));
    }
    return QStringLiteral("%1 kB").arg(bytes / 1024);
}

}  // namespace

struct MediaUploader::Private {
    ApiClient* client = nullptr;
    models::ServerLimits limits;
    int nextHandle = 1;
    QHash<int, QPointer<QNetworkReply>> inFlight;
    QSet<QString> following;
    int firstPollDelayMs = kFirstPollDelayMs;
};

MediaUploader::MediaUploader(ApiClient* client, QObject* parent)
    : QObject(parent), d(std::make_unique<Private>())
{
    d->client = client;
}

MediaUploader::~MediaUploader() { cancelAll(); }

void MediaUploader::setLimits(const models::ServerLimits& limits)
{
    d->limits = limits;
}

QString MediaUploader::mimeTypeFor(const QString& fileName)
{
    static QMimeDatabase db;
    // By suffix only: probing the content would mean opening the file twice,
    // and the server re-sniffs anyway. A wrong guess here costs a 422 with a
    // message we show verbatim, which is the right failure.
    const QMimeType type = db.mimeTypeForFile(fileName, QMimeDatabase::MatchExtension);
    return type.isValid() ? type.name() : QStringLiteral("application/octet-stream");
}

QString MediaUploader::rejectionReason(const QUrl& localFile) const
{
    const QFileInfo info(localFile.toLocalFile());
    if (!info.exists() || !info.isFile()) {
        return tr("That file no longer exists.");
    }
    if (!info.isReadable()) {
        return tr("That file cannot be read.");
    }
    if (info.size() == 0) {
        return tr("That file is empty.");
    }

    const QString mime = mimeTypeFor(info.fileName());
    // 02 §3 — the accepted set is the server's, read at runtime. An empty
    // list means the server did not say, and a capability that cannot be
    // determined is treated as absent: we send it and let the server judge.
    if (!d->limits.supportedMimeTypes.isEmpty()
        && !d->limits.supportedMimeTypes.contains(mime)) {
        return tr("This server does not accept %1 files.").arg(mime);
    }

    const bool isVideo = mime.startsWith(QLatin1String("video/"))
                         || mime.startsWith(QLatin1String("audio/"));
    const qint64 limit = isVideo ? d->limits.videoSizeLimit : d->limits.imageSizeLimit;
    if (limit > 0 && info.size() > limit) {
        return tr("That file is %1; this server accepts up to %2.")
            .arg(humanSize(info.size()), humanSize(limit));
    }
    return {};
}

int MediaUploader::upload(const QUrl& localFile, const QString& description)
{
    const int handle = d->nextHandle++;

    if (d->client == nullptr || !d->client->hasToken()) {
        Q_EMIT failed(handle, tr("Sign in before attaching media."));
        return 0;
    }
    const QString reason = rejectionReason(localFile);
    if (!reason.isEmpty()) {
        Q_EMIT failed(handle, reason);
        return 0;
    }

    const QString path = localFile.toLocalFile();
    auto* file = new QFile(path);
    if (!file->open(QIODevice::ReadOnly)) {
        const QString why = file->errorString();
        delete file;
        Q_EMIT failed(handle, why);
        return 0;
    }

    auto* multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader,
                       mimeTypeFor(QFileInfo(path).fileName()));
    filePart.setRawHeader("Content-Disposition",
                          "form-data; name=\"file\"; filename=\""
                              + headerFileName(QFileInfo(path).fileName()) + '"');
    // The multipart takes ownership of the device, and the reply takes
    // ownership of the multipart — so neither is deleted here.
    file->setParent(multiPart);
    filePart.setBodyDevice(file);
    multiPart->append(filePart);

    if (!description.trimmed().isEmpty()) {
        QHttpPart descriptionPart;
        descriptionPart.setHeader(
            QNetworkRequest::ContentDispositionHeader,
            QVariant(QStringLiteral(R"(form-data; name="description")")));
        descriptionPart.setBody(description.toUtf8());
        multiPart->append(descriptionPart);
    }

    // 02 §6 — v2 is the asynchronous route and is what a video needs. A
    // server without it answers 404 and the caller retries on v1; the
    // composer surfaces that as an ordinary failure rather than a silent one.
    const QUrl url = d->client->apiBase().resolved(QUrl(QStringLiteral("api/v2/media")));
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", platform::userAgent());
    request.setRawHeader("Authorization",
                         QByteArrayLiteral("Bearer ") + d->client->accessToken().toUtf8());

    request.setTransferTimeout(kUploadTimeoutMs);

    QNetworkAccessManager* nam = d->client->networkAccessManager();

    QNetworkReply* reply = nam->post(request, multiPart);
    if (reply == nullptr) {
        delete multiPart;
        Q_EMIT failed(handle, tr("The upload could not be started."));
        return 0;
    }
    multiPart->setParent(reply);
    d->inFlight.insert(handle, reply);

    connect(reply, &QNetworkReply::uploadProgress, this,
            [this, handle](qint64 sent, qint64 total) {
                Q_EMIT progress(handle, sent, total);
            });

    connect(reply, &QNetworkReply::finished, this, [this, handle, reply] {
        reply->deleteLater();
        d->inFlight.remove(handle);

        if (reply->property(kAskedToStop).toBool()) {
            return;   // the caller asked; saying so again helps nobody
        }
        if (reply->error() == QNetworkReply::OperationCanceledError
            || reply->error() == QNetworkReply::TimeoutError) {
            Q_EMIT failed(handle, tr("The server did not answer in time."));
            return;
        }
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();

        if (status < 200 || status >= 300) {
            const QJsonObject error = QJsonDocument::fromJson(payload).object();
            const QString message = error.value(u"error").toString();
            Q_EMIT failed(handle, message.isEmpty()
                                      ? tr("The server refused the upload (%1).")
                                            .arg(status)
                                      : message);
            return;
        }

        const QJsonObject object = QJsonDocument::fromJson(payload).object();
        UploadResult result;
        result.mediaId    = models::readId(object.value(u"id"));
        result.url        = models::readUrl(object.value(u"url")).value_or(QUrl{});
        result.previewUrl = models::readUrl(object.value(u"preview_url")).value_or(QUrl{});
        // 202, or a 200 whose url is still null: either way it is not ready.
        result.processing = status == 202 || result.url.isEmpty();

        if (result.mediaId.isEmpty()) {
            Q_EMIT failed(handle, tr("The server accepted the file but named no "
                                     "attachment."));
            return;
        }
        Q_EMIT finished(handle, result);
        if (result.processing) {
            followProcessing(result.mediaId);
        }
    });

    return handle;
}

int MediaUploader::uploadFromNextcloudFile(const QString& path,
                                           const QString& description)
{
    const int handle = d->nextHandle++;
    if (d->client == nullptr || !d->client->hasToken()) {
        Q_EMIT failed(handle, tr("Sign in before attaching media."));
        return 0;
    }
    // No bytes cross the wire, so there is no progress to report beyond the
    // two endpoints of the request.
    Q_EMIT progress(handle, 0, 1);
    d->client->send(Endpoint::misc::mediaFromNextcloudFile(path, description))
        .then(this, [this, handle](const Result<Response>& r) {
            if (!r) {
                Q_EMIT failed(handle, r.error().serverMessage.isEmpty()
                                          ? r.error().toString()
                                          : r.error().serverMessage);
                return;
            }
            const QJsonObject object = r->object();
            UploadResult result;
            result.mediaId    = models::readId(object.value(u"id"));
            result.url        = models::readUrl(object.value(u"url")).value_or(QUrl{});
            result.previewUrl =
                models::readUrl(object.value(u"preview_url")).value_or(QUrl{});
            result.processing = r->status == 202 || result.url.isEmpty();
            if (result.mediaId.isEmpty()) {
                Q_EMIT failed(handle, tr("The server named no attachment."));
                return;
            }
            Q_EMIT progress(handle, 1, 1);
            Q_EMIT finished(handle, result);
            if (result.processing) {
                followProcessing(result.mediaId);
            }
        });
    return handle;
}

void MediaUploader::setFirstPollDelay(int ms) { d->firstPollDelayMs = ms; }

void MediaUploader::followProcessing(const QString& mediaId)
{
    if (!mediaId.isEmpty() && !d->following.contains(mediaId)) {
        d->following.insert(mediaId);
        pollProcessing(mediaId, 0);
    }
}

void MediaUploader::stopFollowing(const QString& mediaId) { d->following.remove(mediaId); }

void MediaUploader::check(const QString& mediaId)
{
    if (d->client == nullptr || mediaId.isEmpty()) {
        return;
    }
    d->client->send(Endpoint::misc::mediaStatus(mediaId))
        .then(this, [this, mediaId](const Result<Response>& r) {
            if (!r && (r.error().httpStatus == 404 || r.error().httpStatus == 410)) {
                Q_EMIT gone(mediaId);
            }
        });
}

void MediaUploader::pollProcessing(const QString& mediaId, int attempt)
{
    // Widening interval: 1.5 s, 3 s, 6 s, … rather than a fixed poll, because
    // a short video is ready almost at once and a long one is not ready for
    // a minute.
    const int delay = std::min(kMaxPollDelayMs, d->firstPollDelayMs * (1 << std::min(attempt, 10)));
    QTimer::singleShot(delay, this, [this, mediaId, attempt] {
        if (d->client == nullptr || !d->following.contains(mediaId)) {
            return;
        }
        d->client->send(Endpoint::misc::mediaStatus(mediaId))
            .then(this, [this, mediaId, attempt](const Result<Response>& r) {
                if (!d->following.contains(mediaId)) {
                    return;
                }
                if (!r) {
                    const ApiError& e = r.error();
                    if (e.kind == ApiError::Kind::Http && !e.isRetryable()) {
                        // Said for good: it could not be processed.
                        d->following.remove(mediaId);
                        Q_EMIT processingFailed(mediaId, whyOf(e));
                        return;
                    }
                    pollProcessing(mediaId, attempt + 1);
                    return;
                }
                const auto url = models::readUrl(r->object().value(u"url"));
                if (url && !url->isEmpty()) {
                    d->following.remove(mediaId);
                    Q_EMIT processingFinished(mediaId, *url);
                } else {
                    pollProcessing(mediaId, attempt + 1);
                }
            });
    });
}

void MediaUploader::updateDescription(const QString& mediaId,
                                      const QString& description, const QString& focus)
{
    if (d->client == nullptr) {
        return;
    }
    d->client->send(Endpoint::misc::uploadedMedia(mediaId, description, focus))
        .then(this, [this, mediaId](const Result<Response>& r) {
            if (r) {
                Q_EMIT descriptionUpdated(mediaId);
            } else {
                Q_EMIT descriptionFailed(mediaId, whyOf(r.error()));
            }
        });
}

void MediaUploader::cancel(int handle)
{
    if (QPointer<QNetworkReply> reply = d->inFlight.take(handle); !reply.isNull()) {
        reply->setProperty(kAskedToStop, true);
        reply->abort();
    }
}

void MediaUploader::cancelAll()
{
    const auto handles = d->inFlight.keys();
    for (const int handle : handles) {
        cancel(handle);
    }
}

}  // namespace aloha::network
