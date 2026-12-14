// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G58 — Edit profile, from the reader's own profile. What it holds is read
// from verify_credentials (the plain `source` of the bio and the fields, not
// their HTML), and a save sends only what changed, as multipart/form-data.
//
// 05 §6 — a Nextcloud with an external identity backend (LDAP, SAML) answers
// 422 for the name and the picture. That is said as "Your server manages
// your name and picture", never as a failure, and everything else is saved
// anyway.

#include "aloha/models/Account.h"
#include "aloha/network/ApiClient.h"

#include <QObject>
#include <QVariantList>

#include <optional>

namespace aloha::ui {

class ProfileEditor : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool open READ open NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool saving READ saving NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /// The server's identity backend owns the name and the picture.
    Q_PROPERTY(bool managedByServer READ managedByServer NOTIFY changed)
    Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY changed)

    Q_PROPERTY(QString displayName READ displayName WRITE setDisplayName NOTIFY changed)
    Q_PROPERTY(QString note READ note WRITE setNote NOTIFY changed)
    /// [{name, value}], plain text, at most maxFields.
    Q_PROPERTY(QVariantList fields READ fields NOTIFY changed)
    Q_PROPERTY(int maxFields READ maxFields CONSTANT)
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY changed)
    Q_PROPERTY(bool discoverable READ discoverable WRITE setDiscoverable NOTIFY changed)
    Q_PROPERTY(bool indexable READ indexable WRITE setIndexable NOTIFY changed)
    Q_PROPERTY(bool bot READ bot WRITE setBot NOTIFY changed)
    /// "public", "unlisted", "private" or "direct": who sees new posts.
    Q_PROPERTY(QString privacy READ privacy WRITE setPrivacy NOTIFY changed)
    Q_PROPERTY(bool sensitive READ sensitive WRITE setSensitive NOTIFY changed)
    /// What the picture and banner show: the one chosen, else the server's.
    Q_PROPERTY(QString avatarUrl READ avatarUrl NOTIFY changed)
    Q_PROPERTY(QString headerUrl READ headerUrl NOTIFY changed)
    Q_PROPERTY(QString avatarInitials READ avatarInitials NOTIFY changed)
    Q_PROPERTY(int avatarHue READ avatarHue NOTIFY changed)

public:
    static constexpr int kMaxFields = 4;

    explicit ProfileEditor(QObject* parent = nullptr);

    void setClient(network::ApiClient*);

    [[nodiscard]] bool open() const { return open_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool saving() const { return saving_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool managedByServer() const { return managed_; }
    [[nodiscard]] bool hasChanges() const { return !changes().isEmpty(); }

    [[nodiscard]] QString displayName() const { return displayName_; }
    void setDisplayName(const QString&);
    [[nodiscard]] QString note() const { return note_; }
    void setNote(const QString&);
    [[nodiscard]] QVariantList fields() const;
    [[nodiscard]] int maxFields() const { return kMaxFields; }
    [[nodiscard]] bool locked() const { return locked_; }
    void setLocked(bool);
    [[nodiscard]] bool discoverable() const { return discoverable_; }
    void setDiscoverable(bool);
    [[nodiscard]] bool indexable() const { return indexable_; }
    void setIndexable(bool);
    [[nodiscard]] bool bot() const { return bot_; }
    void setBot(bool);
    [[nodiscard]] QString privacy() const { return privacy_; }
    void setPrivacy(const QString&);
    [[nodiscard]] bool sensitive() const { return sensitive_; }
    void setSensitive(bool);
    [[nodiscard]] QString avatarUrl() const;
    [[nodiscard]] QString headerUrl() const;
    [[nodiscard]] QString avatarInitials() const;
    [[nodiscard]] int avatarHue() const;

    /// Only what differs from the profile as it was loaded.
    [[nodiscard]] network::ProfileUpdate changes() const;

    /// A picture read from disk, turned the right way up and written again
    /// without its metadata (a profile picture is the most public picture
    /// there is: it must not carry where it was taken), at most `maxSide`
    /// pixels on its longest side. JPEG, or PNG where it has transparency.
    [[nodiscard]] static std::optional<network::ProfileImage>
    prepareImage(const QString& path, const QString& name, int maxSide, QString* error);

    /// Reads the profile as the server has it now.
    Q_INVOKABLE void begin();
    Q_INVOKABLE void close();
    Q_INVOKABLE void setField(int row, const QString& name, const QString& value);
    Q_INVOKABLE void addField();
    Q_INVOKABLE void removeField(int row);
    /// A file chosen for the picture or the banner; shown at once, sent
    /// with the next save. False, with the reason in `error`, when it
    /// cannot be read.
    Q_INVOKABLE bool pickAvatar(const QUrl& file);
    Q_INVOKABLE bool pickHeader(const QUrl& file);
    /// "Remove": at once, on the server (the picture chosen and not yet
    /// saved is simply dropped).
    Q_INVOKABLE void removeAvatar();
    Q_INVOKABLE void removeHeader();
    Q_INVOKABLE void save();

Q_SIGNALS:
    void changed();
    /// The server took the changes: the account as it is now.
    void saved(const aloha::models::Account& account);

private:
    void apply(const QJsonObject& account);
    void send(const network::ProfileUpdate&, bool retryWithoutIdentity);
    void removePicture(bool avatar);
    void touch();

    struct Field {
        QString name;
        QString value;
        bool operator==(const Field&) const = default;
    };

    network::ApiClient* client_ = nullptr;
    bool open_ = false;
    bool loading_ = false;
    bool saving_ = false;
    bool managed_ = false;
    QString error_;

    // As loaded.
    models::Account original_;
    QString originalNote_;
    QList<Field> originalFields_;
    bool originalIndexable_ = false;
    QString originalPrivacy_ = QStringLiteral("public");
    bool originalSensitive_ = false;

    // As edited.
    QString displayName_;
    QString note_;
    QList<Field> fields_;
    bool locked_ = false;
    bool discoverable_ = false;
    bool indexable_ = false;
    bool bot_ = false;
    QString privacy_ = QStringLiteral("public");
    bool sensitive_ = false;
    std::optional<network::ProfileImage> avatar_;
    std::optional<network::ProfileImage> header_;
    QString avatarPreview_;
    QString headerPreview_;
    int generation_ = 0;
};

}  // namespace aloha::ui
