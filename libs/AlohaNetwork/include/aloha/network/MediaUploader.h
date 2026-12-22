// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 §4 — media is uploaded before the post is sent, not with it. Each
// attachment is its own request, each reports progress, and each can fail
// without taking the others or the draft with it.
//
// The rest of the network layer speaks in Endpoint values, which carry a
// QByteArray body. A multipart upload cannot: the payload is a file that must
// not be read into memory whole, and QHttpMultiPart owns the device. So this
// is the one place that builds its own QNetworkRequest, and it is a class
// rather than an Endpoint factory for exactly that reason.

#include "aloha/network/ApiError.h"

#include <QObject>
#include <QUrl>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace aloha::models {
struct ServerLimits;
}

namespace aloha::network {

class ApiClient;

/// One in-flight upload. Owned by MediaUploader, which deletes it when the
/// request settles; a caller holds the id, never the pointer.
struct UploadResult {
    QString mediaId;
    QUrl    previewUrl;
    QUrl    url;
    /// 07 §4 — a large video comes back 202 with no url and has to be polled
    /// on GET /api/v1/media/{id} until it is processed. The composer shows
    /// "processing" rather than a broken thumbnail.
    bool    processing = false;
};

class MediaUploader : public QObject {
    Q_OBJECT

public:
    explicit MediaUploader(ApiClient* client, QObject* parent = nullptr);
    ~MediaUploader() override;

    /// Rejects before touching the network when the file is missing, is
    /// larger than the server's own stated limit, or has a type the server
    /// does not accept — 07 §4. The limits come from /api/v2/instance, never
    /// from a constant here.
    void setLimits(const models::ServerLimits&);

    /// Returns a client-side handle, emitted back with every signal. Zero
    /// means the upload was refused outright and `failed` has already fired.
    [[nodiscard]] int upload(const QUrl& localFile, const QString& description);

    /// 07 §6 — the Nextcloud path variant. The bytes are copied server-side,
    /// so nothing travels to this machine and back.
    [[nodiscard]] int uploadFromNextcloudFile(const QString& path,
                                              const QString& description);

    /// Alt text can be edited after the upload and before the post; this is
    /// PUT /api/v1/media/{id}.
    void updateDescription(const QString& mediaId, const QString& description,
                           const QString& focus = {});

    /// Asks after a media the server is still working on, less and less
    /// often but for as long as it takes, until it is done, has failed or
    /// stopFollowing() is called. Uploads are followed by themselves.
    void followProcessing(const QString& mediaId);
    void stopFollowing(const QString& mediaId);
    /// Whether the server still has a media uploaded earlier; gone() if not.
    void check(const QString& mediaId);
    /// Before the first question; for tests.
    void setFirstPollDelay(int ms);

    void cancel(int handle);
    void cancelAll();

    /// Exposed for the composer's pre-flight check and for tests.
    [[nodiscard]] static QString mimeTypeFor(const QString& fileName);
    /// The reason a file cannot be sent, or an empty string when it can.
    [[nodiscard]] QString rejectionReason(const QUrl& localFile) const;

Q_SIGNALS:
    void progress(int handle, qint64 sent, qint64 total);
    void finished(int handle, const UploadResult&);
    void failed(int handle, const QString& reason);
    /// A 202 that has since been polled to completion.
    void processingFinished(const QString& mediaId, const QUrl& url);
    /// The server could not process it, or lost it on the way.
    void processingFailed(const QString& mediaId, const QString& reason);
    void descriptionUpdated(const QString& mediaId);
    void descriptionFailed(const QString& mediaId, const QString& reason);
    void gone(const QString& mediaId);

private:
    void pollProcessing(const QString& mediaId, int attempt);

    struct Private;
    std::unique_ptr<Private> d;
};

}  // namespace aloha::network
