// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/ServerDirectory.h"

#include "aloha/models/Json.h"
#include "aloha/network/Ed25519.h"
#include "aloha/platform/AppIdentity.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <chrono>
#include <cmath>

Q_LOGGING_CATEGORY(lcDirectory, "aloha.network.directory")

namespace aloha::network {
namespace {

using namespace std::chrono_literals;
using models::readArray;
using models::readBool;
using models::readDouble;
using models::readInt;
using models::readObject;
using models::readString;

/// The size the directory asks its readers to accept at least.
constexpr qint64 kMaximumBytes = 8'000'000;
constexpr int kTooOldDays = 90;
constexpr int kClockSkewSeconds = 300;

std::optional<QByteArray> fromBase64Url(const QString& text)
{
    auto r = QByteArray::fromBase64Encoding(
        text.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    return r ? std::optional(std::move(*r)) : std::nullopt;
}

/// The payload of an envelope one of `keys` signed. The signature is over the
/// bytes as they are, and is checked before anything reads them.
/// The date of a kept envelope was judged when it was accepted: a clock set
/// back since must not drop it, and the serial that holds back older ones.
std::optional<QJsonObject> openEnvelope(const QByteArray& envelope, const ServerDirectory::Keys& keys,
                                        const QString& list, const QDateTime& now, bool kept)
{
    const QJsonObject outer = QJsonDocument::fromJson(envelope).object();
    const auto payload = fromBase64Url(readString(outer[u"payload"]));
    if (!payload) {
        return std::nullopt;
    }
    const QJsonArray signatures = readArray(outer[u"signatures"]);
    const bool isSigned = std::ranges::any_of(signatures, [&](const QJsonValue& v) {
        const QJsonObject s = readObject(v);
        const auto key = keys.constFind(readString(s[u"kid"]));
        const auto signature = fromBase64Url(readString(s[u"sig"]));
        return key != keys.constEnd() && signature && readString(s[u"alg"]) == u"Ed25519"
            && verifyEd25519(*key, *payload, *signature);
    });
    if (!isSigned) {
        qCWarning(lcDirectory) << "no valid signature on" << list;
        return std::nullopt;
    }
    QJsonObject inner = QJsonDocument::fromJson(*payload).object();
    const auto issued = models::readDateTime(inner[u"issued_at"]);
    if (readString(inner[u"list"]) != list || readInt(inner[u"version"]) != 1 || !issued
        || (!kept && now.secsTo(*issued) > kClockSkewSeconds)) {
        qCWarning(lcDirectory) << "not a list this version can use:" << list;
        return std::nullopt;
    }
    return inner;
}

/// A web address a person may be sent to.
QUrl readPage(const QJsonValue& v)
{
    const QUrl url(readString(v), QUrl::StrictMode);
    // "https://known.example@other.example/" leads to the second one.
    return url.isValid() && url.scheme() == u"https" && !url.host().isEmpty() && url.userInfo().isEmpty()
        ? url : QUrl();
}

DirectoryServer readServer(const QJsonObject& o)
{
    DirectoryServer s;
    s.domain = readString(o[u"domain"]).toLower();
    s.name = readString(o[u"name"], s.domain);
    s.description = readString(o[u"description"]);
    s.longDescription = readString(o[u"long_description"]);
    for (const QJsonValue& v : readArray(o[u"languages"])) {
        s.languages.append(readString(v));
    }
    const QJsonObject region = readObject(o[u"region"]);
    s.hostingCountry = readString(region[u"hosting"]).toUpper();
    s.operatorCountry = readString(region[u"operator_seat"]).toUpper();
    const QJsonObject runBy = readObject(o[u"operator"]);
    s.operatorName = readString(runBy[u"name"]);
    s.operatorWebsite = readPage(runBy[u"website"]);
    const QJsonObject moderation = readObject(o[u"moderation"]);
    s.moderators = readInt(moderation[u"moderators"]);
    s.responseHours = readInt(moderation[u"response_hours"]);
    s.termsUrl = readPage(o[u"terms_url"]);
    s.privacyUrl = readPage(o[u"privacy_url"]);
    for (const QJsonValue& v : readArray(o[u"rules"])) {
        s.rules.append(readString(v));
    }
    s.minimumAge = readInt(o[u"min_age"]);
    s.storageMegabytes = readInt(readObject(o[u"account"])[u"storage_mb"]);
    const QJsonObject signup = readObject(o[u"signup"]);
    s.approval = readString(signup[u"mode"]) == u"approval";
    s.emailRequired = readBool(signup[u"email_required"]);
    s.bluesky = readBool(readObject(o[u"atproto"])[u"enabled"]);
    s.signupState = readString(signup[u"state"]);
    s.capacity = readString(signup[u"capacity"]);
    s.state = readString(o[u"state"]);
    s.weight = readDouble(o[u"weight"], 1.0);
    s.balance = readDouble(o[u"balance"], 1.0);
    return s;
}

/// A plain host name, which is all that may follow https:// here. An address
/// in numbers is none.
bool isHostName(const QString& domain)
{
    static const QRegularExpression pattern(
        QStringLiteral("\\A(?:[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\\.)+[a-z](?:[a-z0-9-]*[a-z0-9])?\\z"));
    return pattern.match(domain).hasMatch();
}

}  // namespace

bool DirectoryServer::isOpen() const
{
    return signupState == u"open" && capacity != u"full" && state != u"full";
}

bool DirectoryServer::speaks(const QString& language) const
{
    return std::ranges::any_of(languages, [&](const QString& l) {
        return l.section(u'-', 0, 0).compare(language, Qt::CaseInsensitive) == 0;
    });
}

QList<DirectoryServer> ServerList::offer(const QString& language, const QString& country,
                                         QRandomGenerator& random) const
{
    struct Ranked {
        int group;
        double draw;
        DirectoryServer server;
    };
    QList<Ranked> ranked;
    for (const DirectoryServer& s : servers) {
        if (!s.isOpen()) {
            continue;
        }
        double weight = std::max(s.weight, 0.01) * std::max(s.balance, 0.01);
        if (!country.isEmpty() && s.hostingCountry == country) {
            weight *= 2;
        }
        ranked.append({(s.speaks(language) ? 0 : 2) + (s.state == u"featured" ? 0 : 1),
                       std::pow(random.generateDouble(), 1.0 / weight), s});
    }
    std::ranges::stable_sort(ranked, [](const Ranked& a, const Ranked& b) {
        return a.group != b.group ? a.group < b.group : a.draw > b.draw;
    });
    QList<DirectoryServer> out;
    for (Ranked& r : ranked) {
        out.append(std::move(r.server));
    }
    return out;
}

ServerDirectory::ServerDirectory(QNetworkAccessManager* nam, const QString& file, QObject* parent)
    : QObject(parent), nam_(nam), file_(file),
      base_(QString::fromLatin1(kWebsite) + QStringLiteral("lists/v1/")),
      roots_{{QStringLiteral("aloha-root-2026"),
              *fromBase64Url(QStringLiteral("ZO7uwcJAyHOrjodIZ3YkovSB5XbcX4num7El5qkBe0o"))}},
      clock_([] { return QDateTime::currentDateTimeUtc(); })
{
}

std::optional<ServerDirectory::KeySet> ServerDirectory::readKeys(const QByteArray& envelope,
                                                                const Keys& roots,
                                                                const QDateTime& now, bool kept)
{
    const auto payload = openEnvelope(envelope, roots, QStringLiteral("keys"), now, kept);
    if (!payload) {
        return std::nullopt;
    }
    KeySet set;
    set.serial = (*payload)[u"serial"].toInteger();
    for (const QJsonValue& v : readArray((*payload)[u"keys"])) {
        const QJsonObject o = readObject(v);
        const auto key = fromBase64Url(readString(o[u"public_key"]));
        const QJsonValue end = o[u"not_after"];
        const auto notAfter = models::readDateTime(end);
        if (key && readString(o[u"alg"]) == u"Ed25519" && readString(o[u"status"]) == u"active"
            && (notAfter ? *notAfter > now : end.isUndefined() || end.isNull())) {
            set.keys.insert(readString(o[u"kid"]), *key);
        }
    }
    return set;
}

std::optional<ServerList> ServerDirectory::readServers(const QByteArray& envelope, const Keys& keys,
                                                       const QDateTime& now, bool kept)
{
    const auto payload = openEnvelope(envelope, keys, QStringLiteral("servers"), now, kept);
    if (!payload) {
        return std::nullopt;
    }
    ServerList list;
    list.serial = (*payload)[u"serial"].toInteger();
    list.issuedAt = *models::readDateTime((*payload)[u"issued_at"]);
    for (const QJsonValue& v : readArray((*payload)[u"entries"])) {
        // One entry this version cannot read must not hide the others.
        if (DirectoryServer s = readServer(readObject(v)); isHostName(s.domain)) {
            list.servers.append(std::move(s));
        }
    }
    return list;
}

void ServerDirectory::load()
{
    if (std::exchange(loaded_, true) || file_.isEmpty()) {
        return;
    }
    QFile file(file_);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    keysEnvelope_ = readString(o[u"keys"]).toLatin1();
    keysTag_ = readString(o[u"keys_etag"]).toLatin1();
    serversEnvelope_ = readString(o[u"servers"]).toLatin1();
    serversTag_ = readString(o[u"servers_etag"]).toLatin1();
}

void ServerDirectory::save() const
{
    if (file_.isEmpty()) {
        return;
    }
    QJsonObject o;
    o[u"keys"] = QString::fromLatin1(keysEnvelope_);
    o[u"keys_etag"] = QString::fromLatin1(keysTag_);
    o[u"servers"] = QString::fromLatin1(serversEnvelope_);
    o[u"servers_etag"] = QString::fromLatin1(serversTag_);
    QDir().mkpath(QFileInfo(file_).path());
    QSaveFile file(file_);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(o).toJson(QJsonDocument::Compact)) < 0 || !file.commit()) {
        qCWarning(lcDirectory) << "the list could not be kept:" << file.errorString();
    }
}

void ServerDirectory::refresh()
{
    if (busy_) {
        return;
    }
    busy_ = true;
    load();
    keys_ = readKeys(keysEnvelope_, roots_, clock_(), true);
    get(QStringLiteral("keys.json"), keys_ ? keysTag_ : QByteArray(),
        [this](const std::optional<QByteArray>& body, const QByteArray& tag) {
            takeKeys(body, tag);
        });
}

void ServerDirectory::takeKeys(const std::optional<QByteArray>& body, const QByteArray& tag)
{
    if (body && !body->isEmpty()) {
        const auto fresh = readKeys(*body, roots_, clock_());
        if (fresh && (!keys_ || fresh->serial > keys_->serial)) {
            keys_ = fresh;
            keysEnvelope_ = *body;
            keysTag_ = tag;
        }
    }
    if (!keys_) {
        busy_ = false;
        Q_EMIT failed();
        return;
    }
    const bool usable = readServers(serversEnvelope_, keys_->keys, clock_(), true).has_value();
    get(QStringLiteral("servers.json"), usable ? serversTag_ : QByteArray(),
        [this](const std::optional<QByteArray>& list, const QByteArray& listTag) {
            takeServers(list, listTag);
        });
}

void ServerDirectory::takeServers(const std::optional<QByteArray>& body, const QByteArray& tag)
{
    busy_ = false;
    auto kept = readServers(serversEnvelope_, keys_->keys, clock_(), true);
    if (body && !body->isEmpty()) {
        auto fresh = readServers(*body, keys_->keys, clock_());
        // An older one would bring back servers that have been taken off.
        if (fresh && (!kept || fresh->serial > kept->serial)) {
            kept = std::move(fresh);
            serversEnvelope_ = *body;
            serversTag_ = tag;
        }
    }
    if (!kept) {
        serversEnvelope_.clear();
        serversTag_.clear();
    }
    save();
    if (!kept || kept->issuedAt.addDays(kTooOldDays) < clock_()) {
        Q_EMIT failed();
        return;
    }
    Q_EMIT ready(*kept);
}

void ServerDirectory::get(const QString& name, const QByteArray& tag, Answer then)
{
    QNetworkRequest request(base_.resolved(QUrl(name)));
    request.setRawHeader("User-Agent", platform::userAgent());
    // Qt would fill in the system's language otherwise.
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    if (!tag.isEmpty()) {
        request.setRawHeader("If-None-Match", tag);
    }
    request.setTransferTimeout(20s);
    QNetworkReply* reply = nam_->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaximumBytes) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, tag, then = std::move(then)] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 304 && !tag.isEmpty()) {
            then(QByteArray(), tag);
        } else if (status == 200 && reply->error() == QNetworkReply::NoError) {
            then(reply->readAll(), reply->rawHeader("ETag"));
        } else {
            then(std::nullopt, {});
        }
    });
}

}  // namespace aloha::network
