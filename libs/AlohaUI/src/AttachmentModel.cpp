// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AttachmentModel.h"
#include <QPointF>
#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QImageReader>
#include "aloha/models/Json.h"
#include "aloha/ui/PhotoFilters.h"
#include "aloha/ui/PrivateMedia.h"

#include <QJsonObject>
#include <QFileInfo>
#include <QMimeDatabase>

namespace aloha::ui {

namespace {
QSet<AttachmentModel*>& trays()
{
    static QSet<AttachmentModel*> all;
    return all;
}
}  // namespace

AttachmentModel::~AttachmentModel() { trays().remove(this); }

AttachmentModel::AttachmentModel(network::MediaUploader* uploader, QObject* parent)
    : QAbstractListModel(parent),
      previews_(QDir(QDir::tempPath()).filePath(QStringLiteral("aloha-previews-XXXXXX")))
{
    trays().insert(this);
    descriptionTimer_.setSingleShot(true);
    descriptionTimer_.setInterval(800);
    connect(&descriptionTimer_, &QTimer::timeout, this, &AttachmentModel::saveDescriptions);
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
                touch(row);
                // What was written or chosen while it was still uploading.
                saveDescription(row);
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

    connect(uploader_, &network::MediaUploader::processingFailed, this,
            [this](const QString& mediaId, const QString& reason) {
                if (const int row = indexOfMediaId(mediaId); row >= 0) {
                    fail(row, Problem::Processing, reason);
                }
            });
    connect(uploader_, &network::MediaUploader::failed, this,
            [this](int handle, const QString& reason) {
                if (starting_) {
                    startFailure_ = reason;
                } else if (const int row = indexOfHandle(handle); row >= 0) {
                    fail(row, Problem::Upload, reason);
                }
            });
    connect(uploader_, &network::MediaUploader::descriptionUpdated, this,
            [this](const QString& mediaId) {
                if (const int row = indexOfMediaId(mediaId); row >= 0 && rows_.at(row).sending) {
                    Row& entry = rows_[row];
                    entry.sending = false;
                    entry.savedDescription = entry.sendingDescription;
                    entry.savedFocus = entry.sendingFocus;
                    saveDescription(row);   // changed again meanwhile
                }
                settleDescriptions();
            });
    connect(uploader_, &network::MediaUploader::descriptionFailed, this,
            [this](const QString& mediaId, const QString& reason) {
                if (const int row = indexOfMediaId(mediaId); row >= 0 && rows_.at(row).sending) {
                    rows_[row].sending = false;
                    fail(row, Problem::Description,
                         tr("The description couldn't be saved: %1").arg(reason));
                }
                settleDescriptions();
            });
    connect(uploader_, &network::MediaUploader::gone, this, [this](const QString& mediaId) {
        const int row = indexOfMediaId(mediaId);
        if (row < 0 || rows_.at(row).existing) {
            return;
        }
        rows_[row].mediaId.clear();
        if (rows_.at(row).localFile.isLocalFile() || !rows_.at(row).nextcloudPath.isEmpty()) {
            start(row);
        } else {
            fail(row, Problem::Upload,
                 tr("The server no longer has this. Remove it and attach it again."));
        }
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
        if (privatemedia::isOurs(row.localFile)) {
            return tr("Picture");   // pasted or made here: its name says nothing
        }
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
            // A failed attachment has something more pressing to say.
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

void AttachmentModel::fail(int row, Problem problem, const QString& reason)
{
    rows_[row].state = State::Failed;
    rows_[row].problem = problem;
    rows_[row].error = reason;
    touch(row);
    Q_EMIT countChanged();
}

QString AttachmentModel::problem() const
{
    for (const Row& row : rows_) {
        if (row.state == State::Failed) {
            return row.problem == Problem::Description
                ? tr("A description couldn't be saved. Try again, or remove the attachment.")
                : tr("An attachment failed. Try it again or remove it.");
        }
    }
    return {};
}

void AttachmentModel::append(const Row& row)
{
    const int at = static_cast<int>(rows_.size());
    beginInsertRows({}, at, at);
    rows_.append(row);
    endInsertRows();
}

void AttachmentModel::start(int row)
{
    Row& entry = rows_[row];
    entry.handle = 0;
    entry.mediaId.clear();
    entry.progress = 0.0;
    entry.error.clear();
    entry.problem = Problem::None;
    entry.state = State::Uploading;
    entry.sending = false;
    entry.savedDescription = entry.description;   // it travels with the file
    entry.savedFocus.clear();
    int handle = 0;
    startFailure_.clear();
    if (uploader_ != nullptr) {
        starting_ = true;
        handle = entry.localFile.isEmpty()
                     ? uploader_->uploadFromNextcloudFile(entry.nextcloudPath, entry.description)
                     : uploader_->upload(entry.localFile, entry.description);
        starting_ = false;
    }
    if (handle == 0 || !startFailure_.isEmpty()) {
        fail(row, Problem::Upload, startFailure_.isEmpty() ? tr("The upload could not be started.")
                                                           : startFailure_);
        return;
    }
    rows_[row].handle = handle;
    touch(row);
    Q_EMIT countChanged();
}

void AttachmentModel::attach(const QUrl& localFile, const QString& description)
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
    row.description = description.trimmed();
    const QString mime =
        network::MediaUploader::mimeTypeFor(QFileInfo(localFile.toLocalFile()).fileName());
    row.isVideo = mime.startsWith(QLatin1String("video/"));
    append(row);
    start(static_cast<int>(rows_.size()) - 1);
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
    append(row);
    start(static_cast<int>(rows_.size()) - 1);
}

void AttachmentModel::drop(const Row& row)
{
    if (uploader_ == nullptr) {
        return;
    }
    if (row.state == State::Uploading) {
        uploader_->cancel(row.handle);
    }
    if (row.state == State::Processing) {
        uploader_->stopFollowing(row.mediaId);
    }
}

bool AttachmentModel::pasteFromClipboard()
{
    auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    if (app == nullptr) {
        return false;
    }
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    if (mime == nullptr) {
        return false;
    }
    // Files first: a copied photo file pastes as itself, not as a re-encoded
    // screenshot of its icon.
    static const QStringList mediaSuffixes{
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"),
        QStringLiteral("webp"), QStringLiteral("heic"), QStringLiteral("avif"), QStringLiteral("mp4"),
        QStringLiteral("mov"), QStringLiteral("webm"), QStringLiteral("m4v")};
    bool attached = false;
    if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            if (url.isLocalFile()
                && mediaSuffixes.contains(QFileInfo(url.toLocalFile()).suffix().toLower())) {
                attach(url);
                attached = true;
            }
        }
    }
    if (!attached && mime->hasImage()) {
        const QImage image = qvariant_cast<QImage>(mime->imageData());
        if (!image.isNull()) {
            const QUrl target = QUrl::fromLocalFile(privatemedia::newFile(QStringLiteral("png")));
            if (image.save(target.toLocalFile(), "PNG")) {
                attach(target);
                attached = true;
            }
        }
    }
    return attached;
}

void AttachmentModel::remove(int row)
{
    if (row < 0 || row >= rows_.size()) {
        return;
    }
    drop(rows_.at(row));
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
    settleDescriptions();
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
    // pushed when the typing pauses rather than held for the status payload —
    // which does not carry it. Posting sends what is still waiting first.
    descriptionTimer_.start();
}

bool AttachmentModel::unsaved(const Row& row)
{
    return row.state == State::Ready && !row.existing && !row.mediaId.isEmpty()
        && (row.description != row.savedDescription || row.focus != row.savedFocus);
}

void AttachmentModel::saveDescription(int row)
{
    Row& entry = rows_[row];
    if (uploader_ == nullptr || entry.sending || !unsaved(entry)) {
        return;
    }
    entry.sending = true;
    entry.sendingDescription = entry.description;
    entry.sendingFocus = entry.focus;
    uploader_->updateDescription(entry.mediaId, entry.description, entry.focus);
}

bool AttachmentModel::saveDescriptions()
{
    descriptionTimer_.stop();
    for (int row = 0; row < rows_.size(); ++row) {
        saveDescription(row);
    }
    awaitingDescriptions_ = std::any_of(rows_.cbegin(), rows_.cend(),
                                        [](const Row& row) { return row.sending; });
    return awaitingDescriptions_;
}

void AttachmentModel::settleDescriptions()
{
    if (awaitingDescriptions_
        && std::none_of(rows_.cbegin(), rows_.cend(), [](const Row& row) { return row.sending; })) {
        awaitingDescriptions_ = false;
        Q_EMIT descriptionsSettled(problem().isEmpty());
    }
}

bool AttachmentModel::canMove() const
{
    return std::all_of(rows_.cbegin(), rows_.cend(), [](const Row& row) {
        return row.localFile.isLocalFile() && QFileInfo::exists(row.localFile.toLocalFile());
    });
}

QSet<QString> AttachmentModel::filesInUse()
{
    QSet<QString> out;
    for (const AttachmentModel* tray : std::as_const(trays())) {
        for (const Row& row : tray->rows_) {
            for (const QUrl& file : {row.localFile, row.originalFile}) {
                if (file.isLocalFile()) {
                    out.insert(file.toLocalFile());
                }
            }
        }
    }
    return out;
}

void AttachmentModel::setFocus(int row, double x, double y)
{
    if (row < 0 || row >= rows_.size() || rows_.at(row).isVideo) {
        return;
    }
    rows_[row].focus = QStringLiteral("%1,%2").arg(std::clamp(x, -1.0, 1.0), 0, 'f', 2)
                                              .arg(std::clamp(y, -1.0, 1.0), 0, 'f', 2);
    touch(row);
    Q_EMIT countChanged();
    descriptionTimer_.start();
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
    // Its own folder, closed to other users, gone with this tray.
    if (!previews_.isValid()) {
        return out;
    }
    for (const QString& name : photoFilterNames()) {
        const QString path = previews_.filePath(
            QStringLiteral("%1-%2.jpg").arg(qHash(original.toString())).arg(name));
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
        const QString path = privatemedia::newFile(QStringLiteral("jpg"));
        if (path.isEmpty() || !applyPhotoFilter(image, filter).save(path, "JPG", 92)) {
            return;
        }
        file = QUrl::fromLocalFile(path);
    }
    // The old upload is left on the server unattached, where it expires.
    drop(entry);
    entry.filter = filter;
    entry.localFile = file;
    entry.previewUrl = QUrl();
    // A filtered picture of a published post is a new one.
    entry.existing = false;
    start(row);
}

void AttachmentModel::retry(int row)
{
    if (row < 0 || row >= rows_.size() || uploader_ == nullptr
        || rows_.at(row).state != State::Failed) {
        return;
    }
    Row& entry = rows_[row];
    if (entry.problem == Problem::Upload || entry.mediaId.isEmpty()
        || (entry.problem == Problem::Processing && entry.localFile.isLocalFile())) {
        if (entry.localFile.isEmpty() && entry.nextcloudPath.isEmpty()) {
            Q_EMIT rejected(tr("The file is no longer known. Remove it and attach it again."));
            return;
        }
        start(row);
        return;
    }
    const bool processing = entry.problem == Problem::Processing;
    entry.problem = Problem::None;
    entry.error.clear();
    entry.state = processing ? State::Processing : State::Ready;
    if (processing) {
        uploader_->followProcessing(entry.mediaId);
    } else {
        saveDescription(row);
    }
    touch(row);
    Q_EMIT countChanged();
}

void AttachmentModel::clear()
{
    if (rows_.isEmpty()) {
        return;
    }
    for (const Row& row : std::as_const(rows_)) {
        drop(row);
    }
    descriptionTimer_.stop();
    awaitingDescriptions_ = false;
    beginResetModel();
    rows_.clear();
    endResetModel();
    Q_EMIT countChanged();
}

void AttachmentModel::addExisting(const QString& mediaId, const QUrl& preview,
                                  const QString& description, bool isVideo, bool attached,
                                  const QString& focus)
{
    if (mediaId.isEmpty() || rows_.size() >= maxAttachments_) {
        return;
    }
    Row entry;
    entry.handle = -1;   // never one of the uploader's
    entry.mediaId = mediaId;
    entry.previewUrl = preview;
    entry.description = entry.savedDescription = description;
    entry.focus = entry.savedFocus = focus;
    entry.state = State::Ready;
    entry.progress = 1.0;
    entry.isVideo = isVideo;
    entry.existing = attached;
    append(entry);
    Q_EMIT countChanged();
}

void AttachmentModel::addFromPost(const QJsonArray& media, bool attached)
{
    for (const QJsonValue& v : media) {
        const QJsonObject m = v.toObject();
        const QString type = m.value(u"type").toString();
        const QJsonObject focus = m.value(u"meta").toObject().value(u"focus").toObject();
        addExisting(models::readId(m.value(u"id")),
                    QUrl(m.value(u"preview_url").toString(m.value(u"url").toString())),
                    m.value(u"description").toString(),
                    type == QLatin1String("video") || type == QLatin1String("gifv"), attached,
                    focus.isEmpty() ? QString()
                                    : QStringLiteral("%1,%2")
                                          .arg(focus.value(u"x").toDouble(), 0, 'f', 2)
                                          .arg(focus.value(u"y").toDouble(), 0, 'f', 2));
    }
}

QJsonArray AttachmentModel::toJson() const
{
    QJsonArray out;
    for (const Row& row : rows_) {
        QJsonObject o{{QStringLiteral("id"), row.mediaId},
                      {QStringLiteral("url"), row.previewUrl.toString()},
                      {QStringLiteral("description"), row.description},
                      {QStringLiteral("video"), row.isVideo}};
        if (!row.focus.isEmpty()) {
            o[u"focus"] = row.focus;
        }
        if (row.localFile.isLocalFile()) {
            o[u"file"] = row.localFile.toLocalFile();
        }
        if (!row.nextcloudPath.isEmpty()) {
            o[u"path"] = row.nextcloudPath;
        }
        if (row.state == State::Processing) {
            o[u"processing"] = true;
        }
        if (unsaved(row) || row.problem == Problem::Description) {
            o[u"unsaved"] = true;
        }
        out.append(o);
    }
    return out;
}

void AttachmentModel::fromJson(const QJsonArray& media)
{
    for (const QJsonValue& value : media) {
        if (rows_.size() >= maxAttachments_) {
            return;
        }
        const QJsonObject o = value.toObject();
        Row entry;
        entry.handle = -1;
        entry.mediaId = o.value(u"id").toString();
        entry.previewUrl = QUrl(o.value(u"url").toString());
        entry.description = o.value(u"description").toString();
        entry.focus = o.value(u"focus").toString();
        entry.isVideo = o.value(u"video").toBool();
        entry.nextcloudPath = o.value(u"path").toString();
        if (const QString file = o.value(u"file").toString(); !file.isEmpty()) {
            entry.localFile = QUrl::fromLocalFile(file);
        }
        if (!o.value(u"unsaved").toBool()) {
            entry.savedDescription = entry.description;
            entry.savedFocus = entry.focus;
        }
        const int row = static_cast<int>(rows_.size());
        if (entry.mediaId.isEmpty()) {
            // Saved before it was uploaded: the file is sent now.
            append(entry);
            start(row);
            continue;
        }
        entry.progress = 1.0;
        entry.state = o.value(u"processing").toBool() ? State::Processing : State::Ready;
        append(entry);
        Q_EMIT countChanged();
        if (uploader_ == nullptr) {
            continue;
        }
        if (entry.state == State::Processing) {
            uploader_->followProcessing(entry.mediaId);
        } else {
            // A server clears away media no post took within a day or so.
            uploader_->check(entry.mediaId);
            saveDescription(row);
        }
    }
}

QJsonArray AttachmentModel::mediaAttributes() const
{
    QJsonArray out;
    for (const Row& row : rows_) {
        if (row.mediaId.isEmpty()) {
            continue;
        }
        QJsonObject o{{QStringLiteral("id"), row.mediaId},
                      {QStringLiteral("description"), row.description}};
        if (!row.focus.isEmpty()) {
            o[u"focus"] = row.focus;
        }
        out.append(o);
    }
    return out;
}

}  // namespace aloha::ui
