// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 07 §4 — the composer's attachment tray. Each attachment is uploaded on its
// own and can fail on its own: one file the server refuses must not take the
// draft, the other three attachments, or the text with it.

#include "aloha/network/MediaUploader.h"

#include <QAbstractListModel>
#include <QPointF>
#include <QJsonArray>
#include <QSet>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

namespace aloha::ui {

class AttachmentModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY countChanged)
    /// 07 §4 / 10 §6 — the pre-post warning. This app cannot generate alt
    /// text, so the one thing it can do is make sure nobody forgets the
    /// field exists.
    Q_PROPERTY(int missingDescriptions READ missingDescriptions NOTIFY countChanged)

public:
    enum class State { Uploading, Processing, Ready, Failed };
    Q_ENUM(State)

    enum Role {
        MediaIdRole = Qt::UserRole + 1,
        LocalPathRole,
        PreviewUrlRole,
        DescriptionRole,
        StateRole,
        ProgressRole,
        ErrorRole,
        IsVideoRole,
        FileNameRole,
    };

    explicit AttachmentModel(network::MediaUploader* uploader,
                             QObject* parent = nullptr);
    ~AttachmentModel() override;

    /// The session owns the uploader and hands it over once the account
    /// exists. The model outlives the swap because QML binds to it through a
    /// CONSTANT property; replacing the object instead would leave every
    /// binding pointing at a deleted one.
    void setUploader(network::MediaUploader*);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    /// 02 §3 — the cap is the server's, read at runtime.
    void setMaxAttachments(int);
    [[nodiscard]] int maxAttachments() const { return maxAttachments_; }
    [[nodiscard]] bool isFull() const { return rows_.size() >= maxAttachments_; }
    /// True while any attachment is still uploading or transcoding. Posting
    /// is blocked until they all settle, because a media_id the server has
    /// not finished with is a 422.
    [[nodiscard]] bool busy() const;
    [[nodiscard]] int missingDescriptions() const;
    /// The ids to send with the status, in tray order.
    [[nodiscard]] QStringList readyMediaIds() const;
    /// Why a post with these cannot go: one of them failed. It is never left
    /// out on the quiet — it is tried again or removed first.
    [[nodiscard]] QString problem() const;
    /// Sends the descriptions and focal points the server does not have yet.
    /// True while any is on its way; descriptionsSettled() follows.
    bool saveDescriptions();
    /// Whether all of them could be sent to another server: that takes the
    /// files themselves.
    [[nodiscard]] bool canMove() const;
    /// The local files that any tray in the app still needs.
    [[nodiscard]] static QSet<QString> filesInUse();

    Q_INVOKABLE void attach(const QUrl& localFile, const QString& description = {});
    /// 07 §6 — a file already on the Nextcloud, copied server-side.
    Q_INVOKABLE void attachNextcloudFile(const QString& path);
    /// G52 — the pictures and videos on the clipboard. False when there are
    /// none, and the text field pastes as usual.
    Q_INVOKABLE bool pasteFromClipboard();
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void setDescription(int row, const QString& text);
    /// G50 — the subject's place, x and y from -1 to 1 (y up), as Mastodon
    /// crops around it.
    Q_INVOKABLE void setFocus(int row, double x, double y);
    /// G50 — one of photoFilterNames() applied to the original picture; the
    /// filtered copy replaces the upload.
    Q_INVOKABLE void applyFilter(int row, const QString& filter);
    /// Small filtered copies for the editor's choices: [{name, url}].
    Q_INVOKABLE [[nodiscard]] QVariantList filterPreviews(int row) const;
    Q_INVOKABLE [[nodiscard]] QString filterOf(int row) const;
    Q_INVOKABLE [[nodiscard]] QPointF focusOf(int row) const;
    Q_INVOKABLE void retry(int row);
    void clear();
    /// G45/G47 — media already on the server (an edited post's, a
    /// redraft's, a draft's), shown as ready without uploading again.
    /// `attached` — they belong to a published post, whose edit carries their
    /// descriptions; the server refuses to change them on their own.
    void addExisting(const QString& mediaId, const QUrl& preview, const QString& description,
                     bool isVideo, bool attached = true, const QString& focus = {});
    /// The media of a post as the API gives them.
    void addFromPost(const QJsonArray& mediaAttachments, bool attached);
    /// Everything there is, for a draft: [{id, url, description, video,
    /// focus, file, path, saved}]. What is not on the server yet has no id.
    [[nodiscard]] QJsonArray toJson() const;
    void fromJson(const QJsonArray&);
    /// G45 — an edit's media_attributes: [{id, description, focus}].
    [[nodiscard]] QJsonArray mediaAttributes() const;

Q_SIGNALS:
    void countChanged();
    /// A refusal that happened before anything was uploaded — too many
    /// attachments, a file too large, a type the server will not take.
    void rejected(const QString& reason);
    /// saveDescriptions() has its answers; false when one was refused, which
    /// its row says.
    void descriptionsSettled(bool ok);

private:
    /// What failed, so that trying again does the right thing.
    enum class Problem { None, Upload, Processing, Description };
    struct Row {
        int     handle = 0;
        QString mediaId;
        QUrl    localFile;
        QString nextcloudPath;
        QUrl    previewUrl;
        QString description;
        QString error;
        State   state = State::Uploading;
        double  progress = 0.0;
        bool    isVideo = false;
        /// Already attached to a post: its description travels with the
        /// edit, not as a media update the server would refuse.
        bool    existing = false;
        /// What the server has, and what it is being told.
        QString savedDescription;
        QString savedFocus;
        QString sendingDescription;
        QString sendingFocus;
        bool    sending = false;
        Problem problem = Problem::None;
        /// G50 — the file as chosen, before any filter; the filter; the focus.
        QUrl    originalFile;
        QString filter = QStringLiteral("original");
        QString focus;
    };

    [[nodiscard]] int indexOfHandle(int handle) const;
    [[nodiscard]] int indexOfMediaId(const QString& mediaId) const;
    void touch(int row);
    void fail(int row, Problem, const QString& reason);
    /// Uploads the row's file (again).
    void start(int row);
    void append(const Row&);
    [[nodiscard]] static bool unsaved(const Row&);
    void saveDescription(int row);
    void settleDescriptions();
    void drop(const Row&);

    /// Pauses in typing, before a description is sent.
    QTimer descriptionTimer_;
    bool awaitingDescriptions_ = false;
    /// Inside uploader_->upload(), whose refusal has no row to go to yet.
    bool starting_ = false;
    QString startFailure_;
    QTemporaryDir previews_;

    network::MediaUploader* uploader_ = nullptr;
    QList<Row> rows_;
    int maxAttachments_ = 4;
};

}  // namespace aloha::ui
