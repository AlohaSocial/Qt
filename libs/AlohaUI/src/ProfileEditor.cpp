// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ProfileEditor.h"

#include "aloha/ui/AvatarIdentity.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QVariantMap>

namespace aloha::ui {

namespace {
constexpr int kAvatarSide = 1024;
constexpr int kHeaderSide = 2048;

QString failure(const network::ApiError& error)
{
    return error.serverMessage.isEmpty() ? error.toString() : error.serverMessage;
}
}  // namespace

ProfileEditor::ProfileEditor(QObject* parent) : QObject(parent) {}

void ProfileEditor::setClient(network::ApiClient* client) { client_ = client; }

void ProfileEditor::touch() { Q_EMIT changed(); }

void ProfileEditor::setDisplayName(const QString& v)
{
    if (displayName_ != v) {
        displayName_ = v;
        touch();
    }
}

void ProfileEditor::setNote(const QString& v)
{
    if (note_ != v) {
        note_ = v;
        touch();
    }
}

void ProfileEditor::setLocked(bool v)
{
    if (locked_ != v) {
        locked_ = v;
        touch();
    }
}

void ProfileEditor::setDiscoverable(bool v)
{
    if (discoverable_ != v) {
        discoverable_ = v;
        touch();
    }
}

void ProfileEditor::setIndexable(bool v)
{
    if (indexable_ != v) {
        indexable_ = v;
        touch();
    }
}

void ProfileEditor::setBot(bool v)
{
    if (bot_ != v) {
        bot_ = v;
        touch();
    }
}

void ProfileEditor::setPrivacy(const QString& v)
{
    static const QStringList allowed{QStringLiteral("public"), QStringLiteral("unlisted"),
                                     QStringLiteral("private"), QStringLiteral("direct")};
    if (allowed.contains(v) && privacy_ != v) {
        privacy_ = v;
        touch();
    }
}

void ProfileEditor::setSensitive(bool v)
{
    if (sensitive_ != v) {
        sensitive_ = v;
        touch();
    }
}

QVariantList ProfileEditor::fields() const
{
    QVariantList out;
    for (const Field& f : fields_) {
        out.append(QVariantMap{{QStringLiteral("name"), f.name},
                               {QStringLiteral("value"), f.value}});
    }
    return out;
}

void ProfileEditor::setField(int row, const QString& name, const QString& value)
{
    if (row < 0 || row >= fields_.size()) {
        return;
    }
    if (fields_[row].name == name && fields_[row].value == value) {
        return;
    }
    fields_[row] = {name, value};
    touch();
}

void ProfileEditor::addField()
{
    if (fields_.size() < kMaxFields) {
        fields_.append(Field{});
        touch();
    }
}

void ProfileEditor::removeField(int row)
{
    if (row >= 0 && row < fields_.size()) {
        fields_.removeAt(row);
        touch();
    }
}

QString ProfileEditor::avatarUrl() const
{
    if (!avatarPreview_.isEmpty()) {
        return avatarPreview_;
    }
    return original_.avatar ? original_.avatar->toString() : QString();
}

QString ProfileEditor::headerUrl() const
{
    if (!headerPreview_.isEmpty()) {
        return headerPreview_;
    }
    return original_.header ? original_.header->toString() : QString();
}

QString ProfileEditor::avatarInitials() const { return ui::avatarInitials(original_); }

int ProfileEditor::avatarHue() const { return ui::avatarHue(original_); }

network::ProfileUpdate ProfileEditor::changes() const
{
    network::ProfileUpdate update;
    if (!open_ || loading_) {
        return update;
    }
    if (displayName_ != original_.displayName) {
        update.displayName = displayName_;
    }
    if (note_ != originalNote_) {
        update.note = note_;
    }
    QList<Field> clean;
    for (const Field& f : fields_) {
        if (!f.name.trimmed().isEmpty() || !f.value.trimmed().isEmpty()) {
            clean.append({f.name.trimmed(), f.value.trimmed()});
        }
    }
    if (clean != originalFields_) {
        QList<network::ProfileUpdate::Field> out;
        for (const Field& f : clean) {
            out.append({f.name, f.value});
        }
        update.fields = out;
        update.previousFieldCount = static_cast<int>(originalFields_.size());
    }
    if (locked_ != original_.locked) {
        update.locked = locked_;
    }
    if (discoverable_ != original_.discoverable) {
        update.discoverable = discoverable_;
    }
    if (indexable_ != originalIndexable_) {
        update.indexable = indexable_;
    }
    if (bot_ != original_.bot) {
        update.bot = bot_;
    }
    if (privacy_ != originalPrivacy_) {
        update.privacy = privacy_;
    }
    if (sensitive_ != originalSensitive_) {
        update.sensitive = sensitive_;
    }
    update.avatar = avatar_;
    update.header = header_;
    return update;
}

void ProfileEditor::apply(const QJsonObject& raw)
{
    if (const auto account = models::Account::fromJson(raw)) {
        original_ = *account;
    }
    const QJsonObject source = raw.value(u"source").toObject();
    originalNote_ = source.contains(u"note") ? source.value(u"note").toString()
                                             : original_.note;
    originalFields_.clear();
    const QJsonArray plain = source.contains(u"fields") ? source.value(u"fields").toArray()
                                                        : raw.value(u"fields").toArray();
    for (const QJsonValue& v : plain) {
        const QJsonObject f = v.toObject();
        originalFields_.append({f.value(u"name").toString(), f.value(u"value").toString()});
    }
    originalIndexable_ = raw.value(u"indexable").toBool();
    originalPrivacy_ = source.value(u"privacy").toString(QStringLiteral("public"));
    originalSensitive_ = source.value(u"sensitive").toBool();

    displayName_ = original_.displayName;
    note_ = originalNote_;
    fields_ = originalFields_;
    locked_ = original_.locked;
    discoverable_ = original_.discoverable;
    indexable_ = originalIndexable_;
    bot_ = original_.bot;
    privacy_ = originalPrivacy_;
    sensitive_ = originalSensitive_;
    avatar_.reset();
    header_.reset();
    avatarPreview_.clear();
    headerPreview_.clear();
}

void ProfileEditor::begin()
{
    if (client_ == nullptr || !client_->hasToken()) {
        return;
    }
    open_ = true;
    loading_ = true;
    managed_ = false;
    error_.clear();
    const int generation = ++generation_;
    touch();
    client_->send(network::Endpoint::accounts::verifyCredentials())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (!r) {
                error_ = failure(r.error());
                touch();
                return;
            }
            apply(r->object());
            touch();
        });
}

void ProfileEditor::close()
{
    ++generation_;
    open_ = false;
    loading_ = false;
    saving_ = false;
    error_.clear();
    avatar_.reset();
    header_.reset();
    avatarPreview_.clear();
    headerPreview_.clear();
    touch();
}

std::optional<network::ProfileImage> ProfileEditor::prepareImage(const QString& path,
                                                                 const QString& name,
                                                                 int maxSide, QString* error)
{
    QImageReader reader(path);
    // Turned the right way up from its EXIF orientation, which the copy
    // written below no longer carries.
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        if (error != nullptr) {
            *error = tr("That image couldn't be read.");
        }
        return std::nullopt;
    }
    if (std::max(image.width(), image.height()) > maxSide) {
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    // Written again from pixels alone: no EXIF, no GPS, no camera, and none
    // of the text keys QImage carries over from the file it read.
    image = QImage(image.constBits(), image.width(), image.height(), image.bytesPerLine(),
                   image.format())
                .copy();
    const bool alpha = image.hasAlphaChannel();
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, alpha ? "PNG" : "JPEG", alpha ? -1 : 90)) {
        if (error != nullptr) {
            *error = tr("That image couldn't be converted.");
        }
        return std::nullopt;
    }
    network::ProfileImage out;
    out.data = data;
    out.filename = name + (alpha ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    out.mimeType = alpha ? QStringLiteral("image/png") : QStringLiteral("image/jpeg");
    return out;
}

bool ProfileEditor::pickAvatar(const QUrl& file)
{
    QString why;
    auto image = prepareImage(file.toLocalFile(), QStringLiteral("avatar"), kAvatarSide, &why);
    if (!image) {
        error_ = why;
        touch();
        return false;
    }
    avatar_ = std::move(image);
    avatarPreview_ = file.toString();
    error_.clear();
    touch();
    return true;
}

bool ProfileEditor::pickHeader(const QUrl& file)
{
    QString why;
    auto image = prepareImage(file.toLocalFile(), QStringLiteral("header"), kHeaderSide, &why);
    if (!image) {
        error_ = why;
        touch();
        return false;
    }
    header_ = std::move(image);
    headerPreview_ = file.toString();
    error_.clear();
    touch();
    return true;
}

void ProfileEditor::removePicture(bool avatar)
{
    if (avatar ? avatar_.has_value() : header_.has_value()) {
        // Chosen and not yet saved: dropped, nothing to tell the server.
        (avatar ? avatar_ : header_).reset();
        (avatar ? avatarPreview_ : headerPreview_).clear();
        touch();
        return;
    }
    if (client_ == nullptr || saving_
        || !(avatar ? original_.avatar.has_value() : original_.header.has_value())) {
        return;
    }
    saving_ = true;
    error_.clear();
    touch();
    const int generation = generation_;
    client_->send(avatar ? network::Endpoint::accounts::removeAvatar()
                         : network::Endpoint::accounts::removeHeader())
        .then(this, [this, generation, avatar](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            saving_ = false;
            if (!r) {
                if (r.error().httpStatus == 422) {
                    managed_ = true;
                } else {
                    error_ = failure(r.error());
                }
                touch();
                return;
            }
            if (const auto account = models::Account::fromJson(r->object())) {
                if (avatar) {
                    original_.avatar = account->avatar;
                } else {
                    original_.header = account->header;
                }
                Q_EMIT saved(original_);
            }
            touch();
        });
}

void ProfileEditor::removeAvatar() { removePicture(true); }

void ProfileEditor::removeHeader() { removePicture(false); }

void ProfileEditor::save()
{
    const network::ProfileUpdate update = changes();
    if (client_ == nullptr || saving_ || update.isEmpty()) {
        return;
    }
    send(update, true);
}

void ProfileEditor::send(const network::ProfileUpdate& update, bool retryWithoutIdentity)
{
    saving_ = true;
    error_.clear();
    touch();
    const int generation = generation_;
    client_->send(network::Endpoint::accounts::updateCredentials(update))
        .then(this, [this, generation, update, retryWithoutIdentity](
                        const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            saving_ = false;
            if (!r) {
                const bool identity =
                    update.displayName || update.avatar || update.header;
                if (r.error().httpStatus == 422 && identity && retryWithoutIdentity) {
                    // The name and the pictures belong to the identity
                    // backend; everything else still goes through.
                    managed_ = true;
                    displayName_ = original_.displayName;
                    avatar_.reset();
                    header_.reset();
                    avatarPreview_.clear();
                    headerPreview_.clear();
                    const network::ProfileUpdate rest = update.withoutIdentity();
                    if (!rest.isEmpty()) {
                        send(rest, false);
                    } else {
                        touch();
                    }
                    return;
                }
                error_ = failure(r.error());
                touch();
                return;
            }
            const QJsonObject raw = r->object();
            const bool managed = managed_;
            apply(raw);
            managed_ = managed;
            touch();
            Q_EMIT saved(original_);
        });
}

}  // namespace aloha::ui
