// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/UpdateChecker.h"

#include "aloha/platform/AppIdentity.h"

#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QVersionNumber>

#include <chrono>

namespace aloha::ui {
namespace {

using namespace std::chrono_literals;

const QString kEnabled = QStringLiteral("updates/enabled");
const QString kAskedAt = QStringLiteral("updates/askedAt");
const QString kLatest = QStringLiteral("updates/latest");
const QString kAnnounced = QStringLiteral("updates/announced");

/// The answer is a few kilobytes; whatever is longer is not one.
constexpr qint64 kMaximumAnswer = 1024 * 1024;

QString withoutPrefix(const QString& tag)
{
    return tag.startsWith(u'v') ? tag.mid(1) : tag;
}

}  // namespace

UpdateChecker::UpdateChecker(bool offered, const QString& version, QObject* parent)
    : QObject(parent), offered_(offered), version_(version),
      endpoint_(QStringLiteral("https://api.github.com/repos/AlohaSocial/Desktop/releases/latest")),
      clock_([] { return QDateTime::currentDateTimeUtc(); })
{
    const QSettings settings;
    enabled_ = settings.value(kEnabled, true).toBool();
    // Known since an earlier day, and still newer than what runs now.
    const QString latest = settings.value(kLatest).toString();
    if (offered_ && enabled_ && isNewer(latest, version_)) {
        available_ = withoutPrefix(latest);
    }
    connect(&timer_, &QTimer::timeout, this, &UpdateChecker::checkIfDue);
}

UpdateChecker::~UpdateChecker() = default;

void UpdateChecker::start()
{
    if (!offered_) {
        return;
    }
    QTimer::singleShot(30s, this, &UpdateChecker::checkIfDue);
    // Looks at the clock every hour; a computer that slept asks when it
    // wakes rather than a day of running time later.
    timer_.start(1h);
}

void UpdateChecker::setEnabled(bool on)
{
    if (enabled_ == on) {
        return;
    }
    enabled_ = on;
    QSettings().setValue(kEnabled, on);
    if (!on) {
        available_.clear();
    }
    Q_EMIT changed();
    checkIfDue();
}

bool UpdateChecker::isNewer(const QString& tag, const QString& than)
{
    qsizetype suffix = 0;
    const QString text = withoutPrefix(tag);
    const QVersionNumber candidate = QVersionNumber::fromString(text, &suffix);
    return !candidate.isNull() && suffix == text.size()
        && candidate > QVersionNumber::fromString(than);
}

void UpdateChecker::checkIfDue()
{
    if (!offered_ || !enabled_) {
        return;
    }
    const QDateTime now = clock_();
    const QDateTime asked = QSettings().value(kAskedAt).toDateTime();
    // A time in the future is a clock that was wrong; it does not count.
    if (asked.isValid() && asked <= now && asked.secsTo(now) < 24 * 3600) {
        return;
    }
    // Noted before the answer: a server that fails is asked tomorrow too,
    // not over and over.
    QSettings().setValue(kAskedAt, now);
    ask();
}

void UpdateChecker::ask()
{
    if (nam_ == nullptr) {
        // Its own, shared with nothing: no cookies and no cache of the
        // accounts' servers.
        nam_ = new QNetworkAccessManager(this);
    }
    QNetworkRequest request(endpoint_);
    request.setRawHeader("User-Agent", platform::userAgent());
    request.setRawHeader("Accept", "application/vnd.github+json");
    // Qt would fill in the system's language otherwise.
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(30s);
    QNetworkReply* reply = nam_->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaximumAnswer) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { read(reply); });
}

void UpdateChecker::read(QNetworkReply* reply)
{
    reply->deleteLater();
    if (!enabled_ || reply->error() != QNetworkReply::NoError
        || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
        return;   // nobody needs to hear that; it asks again tomorrow
    }
    const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
    if (release.value(u"draft").toBool() || release.value(u"prerelease").toBool()) {
        return;
    }
    offer(release.value(u"tag_name").toString());
}

void UpdateChecker::offer(const QString& tag)
{
    if (!isNewer(tag, version_)) {
        return;
    }
    QSettings settings;
    settings.setValue(kLatest, tag);
    available_ = withoutPrefix(tag);
    Q_EMIT changed();
    if (settings.value(kAnnounced).toString() != tag) {
        settings.setValue(kAnnounced, tag);
        Q_EMIT found(available_);
    }
}

void UpdateChecker::openReleasePage() const
{
    // The page of the version, spelled here rather than taken from the
    // answer: whoever answers, only this repository opens.
    QUrl url(QString::fromLatin1(platform::kRepositoryUrl) + QStringLiteral("/releases"));
    const QString tag = QSettings().value(kLatest).toString();
    if (isNewer(tag, version_)) {
        url.setPath(url.path() + QStringLiteral("/tag/") + tag);
    }
    QDesktopServices::openUrl(url);
}

}  // namespace aloha::ui
