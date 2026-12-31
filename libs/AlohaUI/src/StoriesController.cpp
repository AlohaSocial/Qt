// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/StoriesController.h"

#include "aloha/ui/PrivateMedia.h"

#include "aloha/models/Account.h"
#include "aloha/network/Endpoint.h"
#include "aloha/ui/AvatarIdentity.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

namespace aloha::ui {

StoriesController::StoriesController(QObject* parent) : QObject(parent) {}

void StoriesController::configure(network::ApiClient* client, network::MediaUploader* uploader,
                                  bool available, const QString& selfAccountId)
{
    ++generation_;
    client_ = client;
    uploader_ = uploader;
    available_ = available && client != nullptr;
    self_ = selfAccountId;
    answers_.configure(available_ ? client : nullptr);
    rail_.clear();
    Q_EMIT changed();
    if (available_) {
        refresh();
    }
}

QVariantList StoriesController::group(const QJsonValue& carousel, const QString& self,
                                      const QDateTime& now)
{
    struct Person {
        QVariantMap info;
        QVariantList stories;
        bool unseen = false;
    };
    QList<Person> people;
    const auto person = [&people](const QJsonObject& account) -> Person& {
        const QString id = account.value(u"id").toString();
        for (Person& p : people) {
            if (p.info.value(QStringLiteral("accountId")).toString() == id) {
                return p;
            }
        }
        Person p;
        models::Account a;
        if (auto decoded = models::Account::fromJson(account)) {
            a = *decoded;
        }
        p.info = QVariantMap{
            {QStringLiteral("accountId"), id},
            {QStringLiteral("name"), a.bestName()},
            {QStringLiteral("avatar"), account.value(u"avatar_static").toString(account.value(u"avatar").toString())},
            {QStringLiteral("initials"), avatarInitials(a)},
            {QStringLiteral("hue"), avatarHue(a)}};
        people.append(p);
        return people.last();
    };
    const auto add = [&](const QJsonObject& account, const QJsonObject& s, const QJsonValue& seenOverride) {
        const QDateTime published = QDateTime::fromString(
            s.value(u"published_at").toString(s.value(u"created_at").toString()), Qt::ISODate);
        QDateTime expires = QDateTime::fromString(s.value(u"expires_at").toString(), Qt::ISODate);
        // Never longer than a day from posting, whatever the sender claims.
        if (published.isValid()) {
            const QDateTime ceiling = published.addSecs(86400);
            expires = expires.isValid() ? std::min(expires, ceiling) : ceiling;
        }
        if (expires.isValid() && expires <= now) {
            return;
        }
        const QJsonObject media = s.value(u"media").toObject();
        const QString type = s.value(u"type").toString(media.value(u"type").toString());
        const bool seen = seenOverride.isBool() ? seenOverride.toBool() : s.value(u"seen").toBool();
        Person& p = person(account);
        p.unseen = p.unseen || !seen;
        p.stories.append(QVariantMap{
            {QStringLiteral("id"), s.value(u"id").toVariant().toString()},
            {QStringLiteral("url"), s.value(u"url").toString(media.value(u"url").toString())},
            {QStringLiteral("preview"), s.value(u"preview_url").toString(media.value(u"preview_url").toString())},
            {QStringLiteral("video"), type == QLatin1String("video") || type == QLatin1String("gifv")},
            {QStringLiteral("caption"), s.value(u"caption").toString()},
            {QStringLiteral("duration"), std::clamp(s.value(u"duration").toDouble(5), 3.0, 30.0)},
            {QStringLiteral("seen"), seen},
            {QStringLiteral("views"), s.value(u"view_count").toInt(-1)},
            {QStringLiteral("expires"), expires.toLocalTime()}});
    };
    if (carousel.isArray()) {
        for (const QJsonValue& v : carousel.toArray()) {
            const QJsonObject s = v.toObject();
            add(s.value(u"account").toObject(), s, QJsonValue());
        }
    } else {
        for (const QJsonValue& v : carousel.toObject().value(u"nodes").toArray()) {
            const QJsonObject node = v.toObject();
            for (const QJsonValue& s : node.value(u"nodes").toArray()) {
                add(node.value(u"account").toObject(), s.toObject(), node.value(u"seen"));
            }
        }
    }
    QVariantList out;
    QVariantList own;
    for (Person& p : people) {
        if (p.stories.isEmpty()) {
            continue;
        }
        const bool mine = p.info.value(QStringLiteral("accountId")).toString() == self;
        p.info.insert(QStringLiteral("own"), mine);
        p.info.insert(QStringLiteral("unseen"), p.unseen);
        p.info.insert(QStringLiteral("stories"), p.stories);
        (mine ? own : out).append(p.info);
    }
    return own + out;
}

void StoriesController::refresh()
{
    if (!available_ || client_ == nullptr) {
        return;
    }
    loading_ = true;
    Q_EMIT changed();
    const int generation = generation_;
    client_->send(network::Endpoint::stories::carousel())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            loading_ = false;
            if (r) {
                const QJsonDocument doc = QJsonDocument::fromJson(r->body);
                rail_ = group(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), self_,
                              QDateTime::currentDateTimeUtc());
            }
            Q_EMIT changed();
        });
}

void StoriesController::markSeen(const QString& storyId)
{
    if (client_ == nullptr || storyId.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::stories::markSeen(storyId))
        .then(this, [](const network::Result<network::Response>&) {});
}

void StoriesController::remove(const QString& storyId)
{
    if (client_ == nullptr) {
        return;
    }
    client_->send(network::Endpoint::stories::remove(storyId))
        .then(this, [this, storyId](const network::Result<network::Response>& r) {
            if (!r && r.error().httpStatus == 404) {
                // Pixelfed ends a story early on its own route.
                network::Endpoint e;
                e.method = network::Endpoint::Method::Post;
                e.path = QStringLiteral("api/v1.1/stories/self-expire/%1").arg(storyId);
                client_->send(e).then(this, [this](const network::Result<network::Response>& ended) {
                    if (!ended) {
                        Q_EMIT message(tr("That short couldn't be ended."));
                    }
                    refresh();
                });
                return;
            }
            if (!r) {
                Q_EMIT message(tr("That short couldn't be ended."));
            }
            refresh();
        });
}

void StoriesController::postPicture(const QVariant& image, const QString& caption,
                                    int durationSeconds, const QString& description)
{
    if (posting_) {
        return;
    }
    const QImage picture = qvariant_cast<QImage>(image);
    const QString path = picture.isNull() ? QString() : privatemedia::newFile(QStringLiteral("jpg"));
    if (path.isEmpty() || !picture.convertToFormat(QImage::Format_RGB32).save(path, "JPG", 90)) {
        Q_EMIT message(tr("The picture couldn't be made."));
        Q_EMIT posted(false);
        return;
    }
    const QUrl file = QUrl::fromLocalFile(path);
    privatemedia::hold(file);
    post(file, caption, durationSeconds, description);
    if (!posting_) {
        privatemedia::release(file);   // refused before it began
    }
}

void StoriesController::post(const QUrl& localFile, const QString& caption, int durationSeconds,
                             const QString& description)
{
    if (!available_ || uploader_ == nullptr || posting_) {
        return;
    }
    if (const QString why = uploader_->rejectionReason(localFile); !why.isEmpty()) {
        privatemedia::release(localFile);
        Q_EMIT message(tr("Couldn't upload the short: %1").arg(why));
        return;
    }
    // The account it was made with, whichever is shown when it is ready.
    network::ApiClient* client = client_;
    const QString account = self_;
    const QString words = caption.left(500);
    const int seconds = std::clamp(durationSeconds, 3, 30);
    auto* job = new QObject(this);
    const auto finish = [this, job, account, localFile](const QString& said, bool up) {
        posting_ = false;
        privatemedia::release(localFile);
        job->deleteLater();
        Q_EMIT message(said);
        Q_EMIT changed();
        Q_EMIT posted(up);
        if (account == self_) {
            refresh();
        }
    };
    posting_ = true;
    Q_EMIT changed();
    const int handle = uploader_->upload(localFile, description.isEmpty() ? words : description);
    if (handle == 0) {
        finish(tr("Couldn't post the short"), false);
        return;
    }
    connect(uploader_, &network::MediaUploader::finished, job,
            [=](int done, const network::UploadResult& result) {
                if (done != handle) {
                    return;
                }
                client->send(network::Endpoint::stories::create(result.mediaId, words, seconds))
                    .then(job, [finish](const network::Result<network::Response>& r) {
                        finish(r ? tr("Your short is up for 24 hours")
                                 : r.error().serverMessage.isEmpty()
                                     ? tr("Couldn't post the short")
                                     : tr("Couldn't post the short: %1").arg(r.error().serverMessage),
                               r.has_value());
                    });
            });
    connect(uploader_, &network::MediaUploader::failed, job, [finish, handle](int done, const QString& why) {
        if (done == handle) {
            finish(tr("Couldn't upload the short: %1").arg(why), false);
        }
    });
    // Signed out meanwhile.
    connect(uploader_, &QObject::destroyed, job, [this, job, localFile] {
        posting_ = false;
        privatemedia::release(localFile);
        job->deleteLater();
        Q_EMIT changed();
    });
}

}  // namespace aloha::ui
