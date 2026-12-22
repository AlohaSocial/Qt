// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/NextcloudConnection.h"
#include <QTimer>
#include <QFile>
#include <QLocale>
#include <QJsonArray>
#include <QUuid>

#include "aloha/network/NetworkManager.h"
#include "aloha/platform/CredentialStore.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSettings>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace aloha::ui {
namespace {

constexpr auto kService = "com.nextcloud.AlohaSocial.nextcloud";
const QString kFolder = QStringLiteral("Aloha Social");

QString encodePath(const QString& path)
{
    QStringList parts;
    for (const QString& part : path.split(u'/', Qt::SkipEmptyParts)) {
        parts.append(QString::fromUtf8(QUrl::toPercentEncoding(part)));
    }
    return parts.join(u'/');
}

/// The address as a folder: "https://host/nextcloud" resolves "remote.php/…"
/// to the host's root without the slash at its end.
QUrl asFolder(QUrl url)
{
    if (!url.isEmpty() && !url.path().endsWith(u'/')) {
        url.setPath(url.path() + u'/');
    }
    return url;
}

/// Only an address on the Nextcloud that was asked: the password and the
/// poll token go there, and one of them opens in the browser.
bool onServer(const QUrl& url, const QUrl& server)
{
    return url.isValid() && network::isSameOrigin(url, server);
}

}  // namespace

NextcloudConnection::NextcloudConnection(QNetworkAccessManager* nam, QObject* parent)
    : QObject(parent), nam_(nam),
      open_([](const QUrl& url) { QDesktopServices::openUrl(url); })
{
    polling_.setInterval(2000);
    connect(&polling_, &QTimer::timeout, this, &NextcloudConnection::poll);
    draftPush_.setSingleShot(true);
    draftPush_.setInterval(3000);
    connect(&draftPush_, &QTimer::timeout, this, &NextcloudConnection::syncDraftsNow);
    assistantEnabled_ = QSettings().value(QStringLiteral("nextcloud/assistant"), false).toBool();
    // The Assistant's task types are read once per connected account.
    connect(this, &NextcloudConnection::changed, this, [this] {
        if (connected() && assistantEnabled_ && assistantFor_ != user_ + u'@' + server_.toString()) {
            refreshAssistant();
        } else if (!connected() && !assistantTasks_.isEmpty()) {
            assistantTasks_.clear();
            toneChoices_.clear();
            assistantFor_.clear();
            Q_EMIT assistantChanged();
        }
    });
}

void NextcloudConnection::setAccount(const QString& accountId, const QUrl& suggestedServer,
                                     store::DraftRepository* drafts)
{
    polling_.stop();
    if (drafts_ != nullptr) {
        disconnect(drafts_, nullptr, this, nullptr);
    }
    accountId_ = accountId;
    suggested_ = suggestedServer;
    drafts_ = drafts;
    server_.clear();
    user_.clear();
    appPassword_.clear();
    error_.clear();
    syncDrafts_ = false;
    if (!accountId_.isEmpty()) {
        if (const auto stored = platform::CredentialStore::instance().retrieve(
                QString::fromLatin1(kService), accountId_)) {
            const QJsonObject o = QJsonDocument::fromJson(stored->toUtf8()).object();
            server_ = asFolder(QUrl(o.value(u"server").toString()));
            user_ = o.value(u"loginName").toString();
            appPassword_ = o.value(u"appPassword").toString();
        }
        syncDrafts_ = QSettings().value(QStringLiteral("accounts/%1/syncDrafts").arg(accountId_), false).toBool();
    }
    if (drafts_ != nullptr) {
        connect(drafts_, &store::DraftRepository::changed, this, [this](const QString& account) {
            if (account == accountId_ && syncDrafts_ && connected()) {
                draftPush_.start();
            }
        });
    }
    Q_EMIT changed();
    if (connected() && syncDrafts_) {
        syncDraftsNow();
    }
}

void NextcloudConnection::setSyncDrafts(bool on)
{
    if (syncDrafts_ == on) {
        return;
    }
    syncDrafts_ = on;
    QSettings().setValue(QStringLiteral("accounts/%1/syncDrafts").arg(accountId_), on);
    Q_EMIT changed();
    if (on && connected()) {
        syncDraftsNow();
    }
}

// -- Login Flow v2 --------------------------------------------------------------

void NextcloudConnection::connectTo(const QString& server)
{
    QString typed = server.trimmed();
    // A bare name means https: the address is about to be given a password.
    if (!typed.isEmpty() && !typed.contains(QLatin1String("://"))) {
        typed.prepend(QLatin1String("https://"));
    }
    QUrl base = typed.isEmpty() ? suggested_ : QUrl(typed);
    if (!base.isValid() || base.host().isEmpty()) {
        error_ = tr("Enter your Nextcloud's address.");
        Q_EMIT changed();
        return;
    }
    const QHostAddress address(base.host());
    if (base.scheme() != QLatin1String("https")
        && !(base.scheme() == QLatin1String("http")
             && (address.isLoopback() || base.host() == QLatin1String("localhost")))) {
        error_ = tr("Your Nextcloud's address has to start with https://.");
        Q_EMIT changed();
        return;
    }
    base.setPath(base.path().section(QStringLiteral("/index.php"), 0, 0)
                     .section(QStringLiteral("/apps/social"), 0, 0));
    base.setQuery(QString());
    base.setFragment(QString());
    base = asFolder(base);
    polling_.stop();
    error_.clear();
    QNetworkRequest req(base.resolved(QUrl(QStringLiteral("index.php/login/v2"))));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Aloha Social (desktop)"));
    QNetworkReply* reply = nam_->post(req, QByteArray());
    const QString forAccount = accountId_;
    connect(reply, &QNetworkReply::finished, this, [this, reply, base, forAccount] {
        reply->deleteLater();
        if (forAccount != accountId_) {
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject pollInfo = o.value(u"poll").toObject();
        if (reply->error() != QNetworkReply::NoError || pollInfo.isEmpty()) {
            error_ = tr("That address doesn't answer as a Nextcloud.");
            Q_EMIT changed();
            return;
        }
        const QUrl endpoint(pollInfo.value(u"endpoint").toString());
        const QUrl login(o.value(u"login").toString());
        if (!onServer(endpoint, base) || !onServer(login, base)) {
            // A Nextcloud behind a proxy that does not know its own address
            // does this too (overwriteprotocol, overwrite.cli.url).
            error_ = tr("That Nextcloud sent an address on another server, so the sign-in was "
                        "stopped. Its administrator may need to check its own address settings.");
            Q_EMIT changed();
            return;
        }
        server_ = base;
        pollEndpoint_ = endpoint;
        pollToken_ = pollInfo.value(u"token").toString();
        pollsLeft_ = 600;   // twenty minutes, as the flow's own token lives
        open_(login);
        polling_.start();
        Q_EMIT changed();
    });
}

void NextcloudConnection::poll()
{
    if (--pollsLeft_ < 0) {
        polling_.stop();
        error_ = tr("The sign-in in the browser timed out.");
        Q_EMIT changed();
        return;
    }
    QNetworkRequest req(pollEndpoint_);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("token"), pollToken_);
    QNetworkReply* reply = nam_->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    const QString forAccount = accountId_;
    connect(reply, &QNetworkReply::finished, this, [this, reply, forAccount] {
        reply->deleteLater();
        // Switched away meanwhile, or answered twice: the password belongs
        // to the account that asked.
        if (forAccount != accountId_ || !polling_.isActive()) {
            return;
        }
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            return;   // 404 until the person has said yes
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        polling_.stop();
        if (const QUrl named(o.value(u"server").toString()); onServer(named, server_)) {
            server_ = asFolder(named);
        }
        user_ = o.value(u"loginName").toString();
        appPassword_ = o.value(u"appPassword").toString();
        store();
        Q_EMIT changed();
        Q_EMIT message(tr("Your Nextcloud is connected"));
    });
}

void NextcloudConnection::cancel()
{
    polling_.stop();
    Q_EMIT changed();
}

void NextcloudConnection::store()
{
    const QJsonObject o{{QStringLiteral("server"), server_.toString()},
                        {QStringLiteral("loginName"), user_},
                        {QStringLiteral("appPassword"), appPassword_}};
    platform::CredentialStore::instance().store(
        QString::fromLatin1(kService), accountId_,
        QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}

void NextcloudConnection::forgetAccount(const QString& accountId)
{
    if (accountId.isEmpty()) {
        return;
    }
    if (accountId == accountId_) {
        disconnectFromServer();
        return;
    }
    auto& store = platform::CredentialStore::instance();
    if (const auto stored = store.retrieve(QString::fromLatin1(kService), accountId)) {
        const QJsonObject o = QJsonDocument::fromJson(stored->toUtf8()).object();
        const QUrl server = asFolder(QUrl(o.value(u"server").toString()));
        const QString user = o.value(u"loginName").toString();
        const QString password = o.value(u"appPassword").toString();
        if (server.isValid() && !password.isEmpty()) {
            QNetworkRequest req(server.resolved(QUrl(QStringLiteral("ocs/v2.php/core/apppassword"))));
            req.setRawHeader("OCS-APIRequest", "true");
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::SameOriginRedirectPolicy);
            req.setRawHeader("Authorization", "Basic " + (user + u':' + password).toUtf8().toBase64());
            QNetworkReply* reply = nam_->deleteResource(req);
            connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        }
    }
    store.remove(QString::fromLatin1(kService), accountId);
    QSettings().remove(QStringLiteral("accounts/%1/syncDrafts").arg(accountId));
}

void NextcloudConnection::disconnectFromServer()
{
    if (connected()) {
        QNetworkRequest req(server_.resolved(QUrl(QStringLiteral("ocs/v2.php/core/apppassword"))));
        req.setRawHeader("OCS-APIRequest", "true");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
        req.setRawHeader("Authorization",
                         "Basic " + (user_ + u':' + appPassword_).toUtf8().toBase64());
        QNetworkReply* reply = nam_->deleteResource(req);
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    platform::CredentialStore::instance().remove(QString::fromLatin1(kService), accountId_);
    appPassword_.clear();
    user_.clear();
    Q_EMIT changed();
}

// -- WebDAV -------------------------------------------------------------------

QString NextcloudConnection::davRoot() const
{
    return QStringLiteral("remote.php/dav/files/%1/").arg(QString::fromUtf8(QUrl::toPercentEncoding(user_)));
}

QNetworkRequest NextcloudConnection::request(const QString& davPath) const
{
    QNetworkRequest req(server_.resolved(QUrl(davRoot() + encodePath(davPath))));
    req.setRawHeader("Authorization", "Basic " + (user_ + u':' + appPassword_).toUtf8().toBase64());
    req.setRawHeader("OCS-APIRequest", "true");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::SameOriginRedirectPolicy);
    return req;
}

QVariantList NextcloudConnection::parseListing(const QByteArray& xml, const QString& davRoot,
                                               const QString& folder)
{
    QVariantList out;
    QXmlStreamReader reader(xml);
    QVariantMap entry;
    QString text;
    bool folderEntry = false;
    while (!reader.atEnd()) {
        reader.readNext();
        const QStringView name = reader.name();
        if (reader.isStartElement()) {
            text.clear();
            if (name == QLatin1String("response")) {
                entry.clear();
                folderEntry = false;
            } else if (name == QLatin1String("collection")) {
                folderEntry = true;
            }
        } else if (reader.isCharacters()) {
            text += reader.text();
        } else if (reader.isEndElement()) {
            if (name == QLatin1String("href")) {
                const QString decoded = QUrl::fromPercentEncoding(text.toUtf8());
                const qsizetype at = decoded.indexOf(QUrl::fromPercentEncoding(davRoot.toUtf8()));
                QString path = at >= 0 ? decoded.mid(at + QUrl::fromPercentEncoding(davRoot.toUtf8()).size())
                                       : decoded;
                if (path.endsWith(u'/')) {
                    path.chop(1);
                }
                entry.insert(QStringLiteral("path"), path);
                entry.insert(QStringLiteral("name"), path.section(u'/', -1));
            } else if (name == QLatin1String("getcontentlength")) {
                entry.insert(QStringLiteral("size"), text.toLongLong());
            } else if (name == QLatin1String("getcontenttype")) {
                entry.insert(QStringLiteral("type"), text);
            } else if (name == QLatin1String("response")) {
                entry.insert(QStringLiteral("folder"), folderEntry);
                QString self = folder;
                while (self.endsWith(u'/')) {
                    self.chop(1);
                }
                if (entry.value(QStringLiteral("path")).toString() != self) {
                    out.append(entry);
                }
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap x = a.toMap();
        const QVariantMap y = b.toMap();
        if (x.value(QStringLiteral("folder")).toBool() != y.value(QStringLiteral("folder")).toBool()) {
            return x.value(QStringLiteral("folder")).toBool();
        }
        return x.value(QStringLiteral("name")).toString().localeAwareCompare(
                   y.value(QStringLiteral("name")).toString()) < 0;
    });
    return out;
}

void NextcloudConnection::list(const QString& path)
{
    if (!connected()) {
        return;
    }
    QNetworkRequest req = request(path);
    req.setRawHeader("Depth", "1");
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    const QByteArray body =
        "<?xml version=\"1.0\"?><d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/>"
        "<d:getcontentlength/><d:getcontenttype/></d:prop></d:propfind>";
    QNetworkReply* reply = nam_->sendCustomRequest(req, "PROPFIND", body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            Q_EMIT message(tr("Couldn't open the folder"));
            return;
        }
        listing_ = parseListing(reply->readAll(), davRoot(), path);
        listingPath_ = path;
        Q_EMIT listingChanged();
    });
}

void NextcloudConnection::ensureFolder(const QStringList& parts, std::function<void()> then)
{
    if (parts.isEmpty()) {
        then();
        return;
    }
    // MKCOL each level; 405 means it is there already.
    auto remaining = std::make_shared<QStringList>(parts);
    auto made = std::make_shared<QStringList>();
    auto step = std::make_shared<std::function<void()>>();
    *step = [this, remaining, made, step, then] {
        if (remaining->isEmpty()) {
            then();
            return;
        }
        made->append(remaining->takeFirst());
        QNetworkReply* reply = nam_->sendCustomRequest(request(made->join(u'/')), "MKCOL");
        connect(reply, &QNetworkReply::finished, this, [reply, step] {
            reply->deleteLater();
            (*step)();
        });
    };
    (*step)();
}

void NextcloudConnection::put(const QString& path, const QByteArray& bytes,
                              std::function<void(bool)> then)
{
    QNetworkReply* reply = nam_->put(request(path), bytes);
    connect(reply, &QNetworkReply::finished, this, [reply, then] {
        reply->deleteLater();
        then(reply->error() == QNetworkReply::NoError);
    });
}

void NextcloudConnection::saveToFiles(const QUrl& url)
{
    if (!connected() || !url.isValid()) {
        return;
    }
    QNetworkReply* download = nam_->get(QNetworkRequest(url));
    connect(download, &QNetworkReply::finished, this, [this, download, url] {
        download->deleteLater();
        if (download->error() != QNetworkReply::NoError) {
            Q_EMIT message(tr("Couldn't download it"));
            return;
        }
        const QByteArray bytes = download->readAll();
        QString name = QFileInfo(url.path()).fileName();
        if (name.isEmpty()) {
            name = QStringLiteral("aloha-%1").arg(QDateTime::currentSecsSinceEpoch());
        }
        ensureFolder({kFolder, QStringLiteral("Saved")}, [this, bytes, name] {
            put(kFolder + QStringLiteral("/Saved/") + name, bytes, [this](bool ok) {
                Q_EMIT message(ok ? tr("Saved to your Nextcloud, in Aloha Social/Saved")
                                  : tr("Couldn't save it to your Nextcloud"));
            });
        });
    });
}

// -- Talk ---------------------------------------------------------------------

// -- Assistant (G97–G99) ------------------------------------------------------

QNetworkRequest NextcloudConnection::ocsRequest(const QString& path) const
{
    QNetworkRequest req(server_.resolved(QUrl(path)));
    req.setRawHeader("Authorization", "Basic " + (user_ + u':' + appPassword_).toUtf8().toBase64());
    req.setRawHeader("OCS-APIRequest", "true");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::SameOriginRedirectPolicy);
    req.setRawHeader("Accept", "application/json");
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    return req;
}

void NextcloudConnection::setAssistantEnabled(bool on)
{
    if (on == assistantEnabled_) {
        return;
    }
    assistantEnabled_ = on;
    QSettings().setValue(QStringLiteral("nextcloud/assistant"), on);
    if (on) {
        refreshAssistant();
    }
    Q_EMIT changed();
}

bool NextcloudConnection::assistantCan(const QString& type) const
{
    return connected() && assistantEnabled_ && assistantTasks_.contains(type);
}

void NextcloudConnection::parseTaskTypes(const QJsonObject& data, QStringList* types, QVariantList* tones)
{
    const QJsonObject all = data.value(u"types").toObject();
    for (auto it = all.begin(); it != all.end(); ++it) {
        types->append(it.key());
        if (it.key() == QLatin1String("core:text2text:changetone")) {
            const QJsonArray values = it.value().toObject().value(u"inputShapeEnumValues").toObject()
                                          .value(u"tone").toArray();
            for (const QJsonValue& v : values) {
                tones->append(QVariantMap{{QStringLiteral("name"), v.toObject().value(u"name").toString()},
                                          {QStringLiteral("value"), v.toObject().value(u"value").toString()}});
            }
        }
    }
    types->sort();
}

void NextcloudConnection::refreshAssistant()
{
    if (!connected() || !assistantEnabled_) {
        return;
    }
    assistantFor_ = user_ + u'@' + server_.toString();
    QNetworkReply* reply = nam_->get(ocsRequest(QStringLiteral("ocs/v2.php/taskprocessing/tasktypes")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        QStringList types;
        QVariantList tones;
        if (reply->error() == QNetworkReply::NoError) {
            parseTaskTypes(QJsonDocument::fromJson(reply->readAll()).object().value(u"ocs").toObject()
                               .value(u"data").toObject(), &types, &tones);
        }
        assistantTasks_ = types;
        toneChoices_ = tones;
        Q_EMIT assistantChanged();
    });
}

int NextcloudConnection::runAssistant(const QString& type, const QString& input, const QVariantMap& extra)
{
    const int request = nextRequest_++;
    if (!assistantCan(type)) {
        QTimer::singleShot(0, this, [this, request] {
            Q_EMIT assistantFinished(request, false, {}, tr("Your Nextcloud Assistant can't do that."));
        });
        return request;
    }
    QJsonObject in = QJsonObject::fromVariantMap(extra);
    in[u"input"] = input;
    schedule(request, type, in);
    return request;
}

int NextcloudConnection::describeImage(const QUrl& localFile)
{
    const int request = nextRequest_++;
    const auto fail = [this, request](const QString& why) {
        QTimer::singleShot(0, this, [this, request, why] { Q_EMIT assistantFinished(request, false, {}, why); });
    };
    if (!assistantCan(QStringLiteral("core:analyze-images"))) {
        fail(tr("Your Nextcloud Assistant can't describe pictures."));
        return request;
    }
    QFile file(localFile.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) {
        fail(tr("That file cannot be read."));
        return request;
    }
    const QByteArray bytes = file.readAll();
    const QString name = QStringLiteral("describe-%1.%2")
                             .arg(QUuid::createUuid().toString(QUuid::WithoutBraces),
                                  QFileInfo(localFile.toLocalFile()).suffix().toLower());
    const QString folder = kFolder + QStringLiteral("/Assistant");
    ensureFolder({kFolder, QStringLiteral("Assistant")}, [this, request, folder, name, bytes] {
        const QString path = folder + u'/' + name;
        QNetworkReply* reply = nam_->put(this->request(path), bytes);
        connect(reply, &QNetworkReply::finished, this, [this, reply, request, path] {
            reply->deleteLater();
            const qint64 fileId = QString::fromLatin1(reply->rawHeader("OC-FileId")).left(8).toLongLong();
            if (reply->error() != QNetworkReply::NoError || fileId <= 0) {
                Q_EMIT assistantFinished(request, false, {}, tr("Couldn't hand the picture to your Nextcloud."));
                return;
            }
            const QJsonObject in{
                {QStringLiteral("images"), QJsonArray{fileId}},
                {QStringLiteral("input"),
                 QStringLiteral("Describe this picture for someone who cannot see it, in one or two plain "
                                "sentences, in the language %1. No preamble.")
                     .arg(QLocale().nativeLanguageName())}};
            // The copy goes again once the answer is in, whatever it was.
            schedule(request, QStringLiteral("core:analyze-images"), in, [this, path] {
                nam_->sendCustomRequest(this->request(path), "DELETE");
            });
        });
    });
    return request;
}

void NextcloudConnection::schedule(int request, const QString& type, const QJsonObject& input,
                                   std::function<void()> cleanup)
{
    const QJsonObject body{{QStringLiteral("input"), input},
                           {QStringLiteral("type"), type},
                           {QStringLiteral("appId"), QStringLiteral("aloha-social")}};
    QNetworkReply* reply = nam_->post(ocsRequest(QStringLiteral("ocs/v2.php/taskprocessing/schedule")),
                                      QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, request, cleanup] {
        reply->deleteLater();
        const QJsonObject ocs = QJsonDocument::fromJson(reply->readAll()).object().value(u"ocs").toObject();
        const qint64 id = ocs.value(u"data").toObject().value(u"task").toObject().value(u"id").toInteger();
        if (reply->error() != QNetworkReply::NoError || id <= 0) {
            if (cleanup) {
                cleanup();
            }
            const QString why = ocs.value(u"data").toObject().value(u"message").toString();
            Q_EMIT assistantFinished(request, false, {},
                                     why.isEmpty() ? tr("Your Nextcloud Assistant didn't take the task.") : why);
            return;
        }
        // Two minutes at most: a provider still busy by then is not coming.
        pollTask(request, id, 60, cleanup);
    });
}

void NextcloudConnection::pollTask(int request, qint64 taskId, int triesLeft, std::function<void()> cleanup)
{
    QTimer::singleShot(2000, this, [this, request, taskId, triesLeft, cleanup] {
        QNetworkReply* reply = nam_->get(ocsRequest(QStringLiteral("ocs/v2.php/taskprocessing/task/%1").arg(taskId)));
        connect(reply, &QNetworkReply::finished, this, [this, reply, request, taskId, triesLeft, cleanup] {
            reply->deleteLater();
            const QJsonObject task = QJsonDocument::fromJson(reply->readAll()).object().value(u"ocs").toObject()
                                         .value(u"data").toObject().value(u"task").toObject();
            const QString status = task.value(u"status").toString();
            if (status == QLatin1String("STATUS_SUCCESSFUL")) {
                if (cleanup) {
                    cleanup();
                }
                Q_EMIT assistantFinished(request, true,
                                         task.value(u"output").toObject().value(u"output").toString().trimmed(), {});
                return;
            }
            if (status == QLatin1String("STATUS_FAILED") || status == QLatin1String("STATUS_CANCELLED")
                || triesLeft <= 0) {
                if (cleanup) {
                    cleanup();
                }
                const QString why = task.value(u"userFacingErrorMessage").toString();
                Q_EMIT assistantFinished(request, false, {},
                                         !why.isEmpty() ? why
                                         : triesLeft <= 0 ? tr("Your Nextcloud Assistant took too long.")
                                                          : tr("Your Nextcloud Assistant couldn't do it."));
                return;
            }
            pollTask(request, taskId, triesLeft - 1, cleanup);
        });
    });
}

void NextcloudConnection::createTalkRoom(const QString& name)
{
    if (!connected()) {
        return;
    }
    QNetworkRequest req(server_.resolved(QUrl(QStringLiteral("ocs/v2.php/apps/spreed/api/v4/room"))));
    req.setRawHeader("Authorization", "Basic " + (user_ + u':' + appPassword_).toUtf8().toBase64());
    req.setRawHeader("OCS-APIRequest", "true");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::SameOriginRedirectPolicy);
    req.setRawHeader("Accept", "application/json");
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // roomType 3: public, so the people in the conversation can join by link.
    const QJsonObject body{{QStringLiteral("roomType"), 3}, {QStringLiteral("roomName"), name.left(250)}};
    QNetworkReply* reply = nam_->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QString token = QJsonDocument::fromJson(reply->readAll()).object()
                                  .value(u"ocs").toObject().value(u"data").toObject()
                                  .value(u"token").toString();
        if (token.isEmpty()) {
            Q_EMIT message(tr("Couldn't start a call. Is Talk installed on your Nextcloud?"));
            return;
        }
        const QString link = server_.resolved(QUrl(QStringLiteral("call/") + token)).toString();
        Q_EMIT talkRoomCreated(link);
        open_(QUrl(link));
    });
}

// -- Drafts -------------------------------------------------------------------

void NextcloudConnection::syncDraftsNow()
{
    if (!connected() || drafts_ == nullptr || accountId_.isEmpty()) {
        return;
    }
    const QString folder = kFolder + QStringLiteral("/Drafts");
    ensureFolder({kFolder, QStringLiteral("Drafts")}, [this, folder] {
        // Push: each draft as JSON, newest wins on the other side too.
        for (const store::Draft& d : drafts_->drafts(accountId_)) {
            const QJsonObject o{{QStringLiteral("id"), d.id},
                                {QStringLiteral("body"), d.body},
                                {QStringLiteral("spoiler_text"), d.spoilerText},
                                {QStringLiteral("visibility"), d.visibility},
                                {QStringLiteral("in_reply_to_id"), d.inReplyToId},
                                {QStringLiteral("updated_at"), d.updatedAt.toString(Qt::ISODateWithMs)},
                                {QStringLiteral("extra"), d.extra}};
            put(folder + u'/' + d.id + QStringLiteral(".json"),
                QJsonDocument(o).toJson(QJsonDocument::Compact), [](bool) {});
        }
        // Pull: drafts written on another device.
        QNetworkRequest req = request(folder);
        req.setRawHeader("Depth", "1");
        QNetworkReply* reply = nam_->sendCustomRequest(req, "PROPFIND");
        connect(reply, &QNetworkReply::finished, this, [this, reply, folder] {
            reply->deleteLater();
            for (const QVariant& v : parseListing(reply->readAll(), davRoot(), folder)) {
                const QString path = v.toMap().value(QStringLiteral("path")).toString();
                const QString id = QFileInfo(path).completeBaseName();
                if (!path.endsWith(QLatin1String(".json")) || drafts_->get(id)) {
                    continue;
                }
                QNetworkReply* get = nam_->get(request(path));
                connect(get, &QNetworkReply::finished, this, [this, get] {
                    get->deleteLater();
                    const QJsonObject o = QJsonDocument::fromJson(get->readAll()).object();
                    if (o.value(u"id").toString().isEmpty()) {
                        return;
                    }
                    store::Draft d;
                    d.id = o.value(u"id").toString();
                    d.accountId = accountId_;
                    d.body = o.value(u"body").toString();
                    d.spoilerText = o.value(u"spoiler_text").toString();
                    d.visibility = o.value(u"visibility").toString(QStringLiteral("public"));
                    d.inReplyToId = o.value(u"in_reply_to_id").toString();
                    d.extra = o.value(u"extra").toObject();
                    drafts_->save(d);
                });
            }
        });
    });
}

}  // namespace aloha::ui
