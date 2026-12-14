// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AttachmentModel.h"
#include <QPointF>
#include <QUuid>
#include <QDir>
#include <QImageReader>
#include "aloha/ui/PhotoFilters.h"

#include <QJsonObject>
#include <QFileInfo>
#include <QMimeDatabase>

namespace aloha::ui {

AttachmentModel::AttachmentModel(network::MediaUploader* uploader, QObject* parent)
    : QAbstractListModel(parent)
{
    setUploader(uploader);
}

void AttachmentModel::setUploader(network::MediaUploader* uploader)
{
    if (uploader_ == uploader) {
        return;
    }
    if (uploader_ != nullptr) {
        // An attachment uploaded against the previous account's server has a
        // media id that means nothing on this one.
        disconnect(uploader_, nullptr, this, nullptr);
        clear();
    }
    uploader_ = uploader;
    if (uploader_ == nullptr) {
        return;
    }
    connect(uploader_, &network::MediaUploader::progress, this,
            [this](int handle, qint64 sent, qint64 total) {
                const int row = indexOfHandle(handle);
                if (row < 0 || total <= 0) {
                    return;
                }
                rows_[row].progress =
                    static_cast<double>(sent) / static_cast<double>(total);
                touch(row);
            });

    connect(uploader_, &network::MediaUploader::finished, this,
            [this](int handle, const network::UploadResult& result) {
                const int row = indexOfHandle(handle);
                if (row < 0) {
                    return;
                }
                rows_[row].mediaId    = result.mediaId;
                rows_[row].previewUrl = result.previewUrl.isEmpty() ? result.url
                                                                    : result.previewUrl;
                rows_[row].progress   = 1.0;
                rows_[row].state = result.processing ? State::Processing : State::Ready;
                // G50 — a focus chosen while it was still uploading.
                if (!rows_.at(row).focus.isEmpty()) {
                    uploader_->updateDescription(result.mediaId, rows_.at(row).description, rows_.at(row).focus);
                }
                touch(row);
                Q_EMIT countChanged();   // `busy` and the ready-id list moved
            });

    connect(uploader_, &network::MediaUploader::processingFinished, this,
            [this](const QString& mediaId, const QUrl& url) {
                const int row = indexOfMediaId(mediaId);
                if (row < 0) {
                    return;
                }
                if (rows_[row].previewUrl.isEmpty()) {
                    rows_[row].previewUrl = url;
                }
                rows_[row].state = State::Ready;
                touch(row);
                Q_EMIT countChanged();
            });

    connect(uploader_, &network::MediaUploader::failed, this,
            [this](int handle, const QString& reason) {
                const int row = indexOfHandle(handle);
                if (row < 0) {
                    // A refusal before the row existed: too large, wrong type,
                    // not signed in. There is nothing in the tray to mark, so
                    // the composer says it once.
                    Q_EMIT rejected(reason);
                    return;
                }
                rows_[row].state = State::Failed;
                rows_[row].error = reason;
                touch(row);
                Q_EMIT countChanged();
            });
}

int AttachmentModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant AttachmentModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    switch (role) {
    case MediaIdRole:     return row.mediaId;
    case LocalPathRole:   return row.localFile;
    case PreviewUrlRole:  return row.previewUrl;
    case DescriptionRole: return row.description;
    case StateRole:       return QVariant::fromValue(row.state);
    case ProgressRole:    return row.progress;
    case ErrorRole:       return row.error;
    case IsVideoRole:     return row.isVideo;
    case FileNameRole:
        return row.localFile.isEmpty()
                   ? QFileInfo(row.nextcloudPath).fileName()
                   : QFileInfo(row.localFile.toLocalFile()).fileName();
    default: return {};
    }
}

QHash<int, QByteArray> AttachmentModel::roleNames() const
{
    return {
        {MediaIdRole, "mediaId"},         {LocalPathRole, "localPath"},
        {PreviewUrlRole, "previewUrl"},   {DescriptionRole, "description"},
        {StateRole, "state"},             {ProgressRole, "progress"},
        {ErrorRole, "error"},             {IsVideoRole, "isVideo"},
        {FileNameRole, "fileName"},
    };
}

void AttachmentModel::setMaxAttachments(int n)
{
    maxAttachments_ = std::max(1, n);
}

bool AttachmentModel::busy() const
{
    return std::any_of(rows_.cbegin(), rows_.cend(), [](const Row& row) {
        return row.state == State::Uploading || row.state == State::Processing;
    });
}

int AttachmentModel::missingDescriptions() const
{
    return static_cast<int>(std::count_if(
        rows_.cbegin(), rows_.cend(), [](const Row& row) {
            // A failed attachment is not going to be posted, so a missing
            // description on one is not something to warn about.
            return row.state != State::Failed && row.description.trimmed().isEmpty();
        }));
}

QStringList AttachmentModel::readyMediaIds() const
{
    QStringList ids;
    for (const Row& row : rows_) {
        if (row.state == State::Ready && !row.mediaId.isEmpty()) {
            ids.append(row.mediaId);
        }
    }
    return ids;
}

int AttachmentModel::indexOfHandle(int handle) const
{
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).handle == handle) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int AttachmentModel::indexOfMediaId(const QString& mediaId) const
{
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).mediaId == mediaId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void AttachmentModel::touch(int row)
{
    const QModelIndex idx = index(row, 0);
    Q_EMIT dataChanged(idx, idx);
}

void AttachmentModel::attach(const QUrl& localFile)
{
    if (uploader_ == nullptr) {
        Q_EMIT rejected(tr("Not connected to a server."));
        return;
    }
    if (isFull()) {
        Q_EMIT rejected(tr("This server takes at most %n attachment(s).", nullptr,
                           maxAttachments_));
        return;
    }
    // Checked before a row appears: a tray entry that vanishes a frame later
    // reads as a bug, and the reason is more useful than the flicker.
    const QString reason = uploader_->rejectionReason(localFile);
    if (!reason.isEmpty()) {
        Q_EMIT rejected(reason);
        return;
    }

    Row row;
    row.localFile = localFile;
    const QString mime =
        network::MediaUploader::mimeTypeFor(QFileInfo(localFile.toLocalFile()).fileName());
    row.isVideo = mime.startsWith(QLatin1String("video/"));

    beginInsertRows({}, static_cast<int>(rows_.size()), static_cast<int>(rows_.size()));
    rows_.append(row);
    endInsertRows();

    // upload() can refuse before it returns, in which case its `failed`
    // signal arrives with a handle this row does not have yet. A zero handle
    // means exactly that, and the row is marked rather than left spinning.
    const int handle = uploader_->upload(localFile, QString{});
    if (handle == 0) {
        rows_.last().state = State::Failed;
        rows_.last().error = tr("The upload could not be started.");
    } else {
        rows_.last().handle = handle;
    }
    touch(static_cast<int>(rows_.size()) - 1);
    Q_EMIT countChanged();
}

void AttachmentModel::attachNextcloudFile(const QString& path)
{
    if (uploader_ == nullptr) {
        Q_EMIT rejected(tr("Not connected to a server."));
        return;
    }
    if (isFull()) {
        Q_EMIT rejected(tr("This server takes at most %n attachment(s).", nullptr,
                           maxAttachments_));
        return;
    }
    Row row;
    row.nextcloudPath = path;
    static const QMimeDatabase db;
    row.isVideo = db.mimeTypeForFile(path, QMimeDatabase::MatchExtension)
                      .name()
                      .startsWith(QLatin1String("video/"));

    beginInsertRows({}, static_cast<int>(rows_.size()), static_cast<int>(rows_.size()));
    rows_.append(row);
    endInsertRows();

    const int handle = uploader_->uploadFromNextcloudFile(path, QString{});
    if (handle == 0) {
        rows_.last().state = State::Failed;
        rows_.last().error = tr("The upload could not be started.");
    } else {
        rows_.last().handle = handle;
    }
    touch(static_cast<int>(rows_.size()) - 1);
    Q_EMIT countChanged();
}

void AttachmentModel::remove(int row)
{
    if (row < 0 || row >= rows_.size()) {
        return;
    }
    if (rows_.at(row).state == State::Uploading && uploader_ != nullptr) {
        uploader_->cancel(rows_.at(row).handle);
    }
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
}

void AttachmentModel::setDescription(int row, const QString& text)
{
    if (row < 0 || row >= rows_.size() || rows_.at(row).description == text) {
        return;
    }
    rows_[row].description = text;
    touch(row);
    Q_EMIT countChanged();   // missingDescriptions moved

    // Alt text can be edited after the upload and before the post, so it is
    // pushed as it changes rather than held for the status payload — which
    // does not carry it.
    if (!rows_.at(row).mediaId.isEmpty() && !rows_.at(row).existing && uploader_ != nullptr) {
        uploader_->updateDescription(rows_.at(row).mediaId, text, rows_.at(row).focus);
    }
}

void AttachmentModel::setFocus(int row, double x, double y)
{
    if (row < 0 || row >= rows_.size() || rows_.at(row).isVideo) {
        return;
    }
    rows_[row].focus = QStringLiteral("%1,%2").arg(std::clamp(x, -1.0, 1.0), 0, 'f', 2)
                                              .arg(std::clamp(y, -1.0, 1.0), 0, 'f', 2);
    touch(row);
    if (!rows_.at(row).mediaId.isEmpty() && !rows_.at(row).existing && uploader_ != nullptr) {
        uploader_->updateDescription(rows_.at(row).mediaId, rows_.at(row).description, rows_.at(row).focus);
    }
}

QPointF AttachmentModel::focusOf(int row) const
{
    if (row < 0 || row >= rows_.size() || rows_.at(row).focus.isEmpty()) {
        return {};
    }
    const QStringList xy = rows_.at(row).focus.split(u',');
    return {xy.value(0).toDouble(), xy.value(1).toDouble()};
}

QString AttachmentModel::filterOf(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_.at(row).filter : QString();
}

QVariantList AttachmentModel::filterPreviews(int row) const
{
    QVariantList out;
    if (row < 0 || row >= rows_.size() || rows_.at(row).isVideo) {
        return out;
    }
    const QUrl original = rows_.at(row).originalFile.isValid() ? rows_.at(row).originalFile
                                                               : rows_.at(row).localFile;
    QImageReader reader(original.toLocalFile());
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        return out;
    }
    const QImage small = image.scaled(160, 160, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QString dir = QDir::temp().filePath(QStringLiteral("aloha-filters"));
    QDir().mkpath(dir);
    for (const QString& name : photoFilterNames()) {
        const QString path = dir + QStringLiteral("/%1-%2.jpg").arg(qHash(original.toString())).arg(name);
        applyPhotoFilter(small, name).save(path, "JPG", 85);
        out.append(QVariantMap{{QStringLiteral("name"), name},
                               {QStringLiteral("url"), QUrl::fromLocalFile(path)}});
    }
    return out;
}

void AttachmentModel::applyFilter(int row, const QString& filter)
{
    if (row < 0 || row >= rows_.size() || rows_.at(row).isVideo || uploader_ == nullptr
        || !rows_.at(row).localFile.isLocalFile()) {
        return;
    }
    Row& entry = rows_[row];
    if (!entry.originalFile.isValid()) {
        entry.originalFile = entry.localFile;
    }
    if (filter == entry.filter) {
        return;
    }
    QUrl file = entry.originalFile;
    if (filter != QLatin1String("original")) {
        QImageReader reader(entry.originalFile.toLocalFile());
        reader.setAutoTransform(true);
        const QImage image = reader.read();
        if (image.isNull()) {
            return;
        }
        const QString path = QDir::temp().filePath(QStringLiteral("aloha-%1-%2.jpg")
                                                       .arg(QUuid::createUuid().toString(QUuid::WithoutBraces), filter));
        if (!applyPhotoFilter(image, filter).save(path, "JPG", 92)) {
            return;
        }
        file = QUrl::fromLocalFile(path);
    }
    // The old upload is left on the server unattached, where it expires.
    if (entry.state == State::Uploading) {
        uploader_->cancel(entry.handle);
    }
    entry.filter = filter;
    entry.localFile = file;
    entry.mediaId.clear();
    entry.previewUrl = QUrl();
    entry.progress = 0.0;
    entry.error.clear();
    entry.state = State::Uploading;
    const int handle = uploader_->upload(file, entry.description);
    if (handle == 0) {
        entry.state = State::Failed;
        entry.error = tr("The upload could not be started.");
    } else {
        entry.handle = handle;
    }
    touch(row);
    Q_EMIT countChanged();
}

void AttachmentModel::retry(int row)
{
    if (row < 0 || row >= rows_.size() || uploader_ == nullptr) {
        return;
    }
    Row& entry = rows_[row];
    if (entry.state != State::Failed) {
        return;
    }
    entry.state    = State::Uploading;
    entry.error.clear();
    entry.progress = 0.0;
    const int handle = entry.localFile.isEmpty()
                           ? uploader_->uploadFromNextcloudFile(entry.nextcloudPath,
                                                                entry.description)
                           : uploader_->upload(entry.localFile, entry.description);
    if (handle == 0) {
        entry.state = State::Failed;
        entry.error = tr("The upload could not be started.");
    } else {
        entry.handle = handle;
    }
    touch(row);
    Q_EMIT countChanged();
}

void AttachmentModel::clear()
{
    if (rows_.isEmpty()) {
        return;
    }
    if (uploader_ != nullptr) {
        for (const Row& row : rows_) {
            if (row.state == State::Uploading) {
                uploader_->cancel(row.handle);
            }
        }
    }
    beginResetModel();
    rows_.clear();
    endResetModel();
    Q_EMIT countChanged();
}

void AttachmentModel::addExisting(const QString& mediaId, const QUrl& preview,
                                  const QString& description, bool isVideo)
{
    if (mediaId.isEmpty() || rows_.size() >= maxAttachments_) {
        return;
    }
    static int nextHandle = 1'000'000;
    Row entry;
    entry.handle = ++nextHandle;
    entry.mediaId = mediaId;
    entry.previewUrl = preview;
    entry.description = description;
    entry.state = State::Ready;
    entry.progress = 1.0;
    entry.isVideo = isVideo;
    entry.existing = true;
    beginInsertRows({}, static_cast<int>(rows_.size()), static_cast<int>(rows_.size()));
    rows_.append(entry);
    endInsertRows();
    Q_EMIT countChanged();
}

QJsonArray AttachmentModel::toJson() const
{
    QJsonArray out;
    for (const Row& row : rows_) {
        if (row.state != State::Ready || row.mediaId.isEmpty()) {
            continue;
        }
        out.append(QJsonObject{{QStringLiteral("id"), row.mediaId},
                               {QStringLiteral("url"), row.previewUrl.toString()},
                               {QStringLiteral("description"), row.description},
                               {QStringLiteral("video"), row.isVideo}});
    }
    return out;
}

void AttachmentModel::fromJson(const QJsonArray& media)
{
    for (const QJsonValue& value : media) {
        const QJsonObject o = value.toObject();
        addExisting(o.value(u"id").toString(), QUrl(o.value(u"url").toString()),
                    o.value(u"description").toString(), o.value(u"video").toBool());
    }
}

QJsonArray AttachmentModel::mediaAttributes() const
{
    QJsonArray out;
    for (const Row& row : rows_) {
        if (!row.mediaId.isEmpty()) {
            out.append(QJsonObject{{QStringLiteral("id"), row.mediaId},
                                   {QStringLiteral("description"), row.description}});
        }
    }
    return out;
}

}  // namespace aloha::ui
