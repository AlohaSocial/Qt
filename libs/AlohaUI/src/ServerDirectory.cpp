// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ServerDirectory.h"

#include "aloha/network/NetworkManager.h"
#include "aloha/platform/AppIdentity.h"
#include "aloha/platform/SignatureVerifier.h"
#include "aloha/store/Database.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

#include <algorithm>
#include <chrono>

namespace aloha::ui {
namespace {

using namespace std::chrono_literals;
using models::DirectoryServer;
using network::ListProblem;

Q_LOGGING_CATEGORY(lcDirectory, "aloha.ui.directory")

const QString kKeys = QStringLiteral("keys");
const QString kServers = QStringLiteral("servers");

/// As long as the directory lets a list be cached.
constexpr auto kFresh = 5min;
constexpr auto kPatience = 20s;
constexpr qint64 kLargestInstance = 1'000'000;

/// Names in the reader's language are only in Qt for English; elsewhere a
/// language or a country is called what it calls itself.
bool inEnglish()
{
    return QLocale().language() == QLocale::English;
}

QString languageName(const QString& code)
{
    const QLocale::Language language = QLocale::codeToLanguage(code.section(u'-', 0, 0));
    if (language == QLocale::AnyLanguage || language == QLocale::C) {
        return {};
    }
    const QString english = QLocale::languageToString(language);
    const QString own = QLocale(language).nativeLanguageName();
    // Qt's "American English" and "español de España" are a country's.
    if (inEnglish() || own.isEmpty() || language == QLocale::English) {
        return english;
    }
    return language == QLocale::Spanish ? QStringLiteral("español") : own;
}

QString countryName(const QString& code)
{
    const QLocale::Territory country = QLocale::codeToTerritory(code);
    if (country == QLocale::AnyTerritory) {
        return {};
    }
    const QLocale there(QLocale::AnyLanguage, country);
    return inEnglish() || there.territory() != country || there.script() != QLocale::LatinScript
               ? QLocale::territoryToString(country)
               : there.nativeTerritoryName();
}

QByteArray contentsOf(const QString& path)
{
    QFile file(path);
    return file.size() <= network::kLargestList && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QNetworkRequest plainRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", platform::userAgent());
    request.setRawHeader("Accept", "application/json");
    // Qt would fill in the system's language otherwise.
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kPatience);
    return request;
}

}  // namespace

ServerDirectory::Trust ServerDirectory::builtInTrust()
{
    Trust trust;
    trust.rootKeys.insert(QStringLiteral("aloha-root-2026"),
                          network::decodePublicKey(QStringLiteral("ZO7uwcJAyHOrjodIZ3YkovSB5XbcX4num7El5qkBe0o")));
    trust.verifier = platform::SignatureVerifier::system();
    trust.clock = [] { return QDateTime::currentDateTimeUtc(); };
    return trust;
}

ServerDirectory::ServerDirectory(QNetworkAccessManager* network, QObject* parent)
    : QObject(parent), network_(network), trust_(builtInTrust()),
      opener_([](const QUrl& url) { QDesktopServices::openUrl(url); }),
      base_(QStringLiteral("https://directory.aloha.social/lists/v1/")),
      language_(QLocale::languageToCode(QLocale().language()))
{
}

void ServerDirectory::setTrust(Trust trust)
{
    trust_ = std::move(trust);
    Q_EMIT changed();
}

// ---- The list ------------------------------------------------------------

void ServerDirectory::open()
{
    if (!offered()) {
        return;
    }
    setBlueskyOnly(false);
    error_.clear();
    note_.clear();
    show();
    unchoose();
    if (!fetched_.isValid() || fetched_.durationElapsed() > kFresh) {
        reload();
    }
}

void ServerDirectory::reload()
{
    if (!offered() || loading_) {
        return;
    }
    loading_ = true;
    error_.clear();
    note_.clear();
    Q_EMIT changed();
    refresh(false);
}

void ServerDirectory::refresh(bool lastTry)
{
    // The keys first and each time: they say whether the kept list may still
    // be used at all.
    const auto address = [this](const QString& name) {
        QNetworkRequest request = plainRequest(base_.resolved(QUrl(name + QStringLiteral(".json"))));
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        return request;
    };
    const auto refused = [this, lastTry] {
        // A key may have been replaced between the two answers.
        if (lastTry) {
            failed(Failure::NotGenuine);
        } else {
            refresh(true);
        }
    };
    fetch(address(kKeys), network::kLargestList, [=, this](const std::optional<QByteArray>& keys) {
        if (!keys) {
            failed(Failure::Unreachable);
            return;
        }
        if (!keep(*keys, kKeys)) {
            refused();
            return;
        }
        fetch(address(kServers), network::kLargestList, [=, this](const std::optional<QByteArray>& list) {
            if (!list) {
                failed(Failure::Unreachable);
                return;
            }
            if (!keep(*list, kServers)) {
                refused();
                return;
            }
            fetched_.start();
            closed_.clear();
            loading_ = false;
            show();
            Q_EMIT changed();
        });
    });
}

void ServerDirectory::failed(Failure why)
{
    fetched_.invalidate();
    loading_ = false;
    show();
    const auto kept = keptServers();
    if (kept && !kept->tooOld(trust_.clock())) {
        error_.clear();
        note_ = tr("The list could not be updated. This one is from %1.")
                    .arg(QLocale().toString(kept->issuedAt.toLocalTime().date(), QLocale::LongFormat));
    } else {
        error_ = why == Failure::Unreachable
                     ? tr("The list of servers could not be loaded because the Aloha Directory did not answer.")
                     : tr("The list of servers could not be loaded because its signature could not be confirmed.");
    }
    Q_EMIT changed();
}

void ServerDirectory::fetch(QNetworkRequest request, qint64 largest, const Answer& answer)
{
    if (network_ == nullptr) {
        network_ = network::makeNetworkManager(this);
    }
    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::readyRead, reply, [reply, largest] {
        if (reply->bytesAvailable() > largest) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, largest, answer] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError
            || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200
            || reply->bytesAvailable() > largest) {
            answer(std::nullopt);
            return;
        }
        answer(reply->readAll());
    });
}

// ---- What is kept --------------------------------------------------------

void ServerDirectory::readKept()
{
    if (read_) {
        return;
    }
    read_ = true;
    if (folder_.isEmpty()) {
        folder_ = QFileInfo(store::Database::defaultFilePath()).path() + QStringLiteral("/directory");
    }
    keys_ = contentsOf(folder_ + QStringLiteral("/keys.json"));
    list_ = contentsOf(folder_ + QStringLiteral("/servers.json"));
}

void ServerDirectory::store(const QString& name, const QByteArray& envelope)
{
    QByteArray& held = name == kKeys ? keys_ : list_;
    if (held == envelope) {
        return;
    }
    held = envelope;
    const QString path = folder_ + u'/' + name + QStringLiteral(".json");
    if (envelope.isEmpty()) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(folder_);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(envelope) != envelope.size() || !file.commit()) {
        // It still counts until the app is closed.
        qCWarning(lcDirectory) << "could not keep" << path << file.errorString();
    }
}

// A wrong clock is not a list's fault: it keeps its place and its serial. For
// any other reason a kept copy that no longer opens is dropped.

ServerDirectory::Kept ServerDirectory::keptKeySet()
{
    readKept();
    auto kept = network::openSignedList(keys_, kKeys, trust_.rootKeys, *trust_.verifier, trust_.clock());
    if (!kept && kept.error() != ListProblem::Clock) {
        store(kKeys, {});
    }
    return kept;
}

ServerDirectory::Kept ServerDirectory::keptServers()
{
    const auto keys = keptKeySet();
    if (!keys && keys.error() == ListProblem::Clock) {
        return std::unexpected(ListProblem::Clock);
    }
    // Dropped when none of the keys that signed it is trusted any more. It
    // goes together with its serial, or a list forged with a stolen key and a
    // huge serial would hold back every genuine one after it.
    auto kept = network::openSignedList(list_, kServers,
                                        keys ? network::activeListKeys(*keys, trust_.clock()) : network::ListKeys(),
                                        *trust_.verifier, trust_.clock());
    if (!kept && kept.error() != ListProblem::Clock) {
        store(kServers, {});
    }
    return kept;
}

bool ServerDirectory::keep(const QByteArray& envelope, const QString& name)
{
    const bool isKeySet = name == kKeys;
    const auto keys = keptKeySet();
    const network::ListKeys trusted = isKeySet ? trust_.rootKeys
                                      : keys   ? network::activeListKeys(*keys, trust_.clock())
                                               : network::ListKeys();
    const auto fetched = network::openSignedList(envelope, name, trusted, *trust_.verifier, trust_.clock());
    if (!fetched) {
        qCWarning(lcDirectory) << name << "was refused:" << static_cast<int>(fetched.error());
        return false;
    }
    const auto kept = isKeySet ? keys : keptServers();
    if (kept && !network::mayReplace(*kept, *fetched)) {
        qCWarning(lcDirectory) << name << "was refused:" << static_cast<int>(ListProblem::Replay);
        return false;
    }
    store(name, envelope);
    return true;
}

// ---- The rows ------------------------------------------------------------

void ServerDirectory::show()
{
    all_.clear();
    const QDateTime now = trust_.clock();
    if (const auto kept = keptServers()) {
        if (kept->tooOld(now)) {
            error_ = tr("The list of servers could not be loaded because the last one is too old.");
        } else {
            all_ = models::directoryServers(kept->payload.value(u"entries").toArray());
            if (kept->expired(now)) {
                note_ = tr("This list is from %1 and may be out of date.")
                            .arg(QLocale().toString(kept->issuedAt.toLocalTime().date(), QLocale::LongFormat));
            }
        }
    }
    arrange();
}

void ServerDirectory::arrange()
{
    for (DirectoryServer& s : all_) {
        if (closed_.contains(s.domain)) {
            s.signUp = DirectoryServer::SignUp::Closed;
            s.places = DirectoryServer::Places::Full;
        }
    }
    models::sortForReader(all_, language_);
    QVariantList rows;
    for (const DirectoryServer& s : std::as_const(all_)) {
        if (!blueskyOnly_ || s.bluesky) {
            // The first one is the suggestion, if it can be joined.
            rows.append(row(s, rows.isEmpty() && s.joinable()));
        }
    }
    if (rows != rows_) {
        rows_ = rows;
        Q_EMIT serversChanged();
    }
}

QVariantMap ServerDirectory::row(const DirectoryServer& s, bool suggested) const
{
    QStringList languages;
    for (const QString& code : s.languages) {
        if (const QString name = languageName(code); !name.isEmpty() && !languages.contains(name)) {
            languages.append(name);
        }
    }
    using Places = DirectoryServer::Places;
    using SignUp = DirectoryServer::SignUp;
    const QString places = s.places == Places::Plenty ? tr("Plenty of places")
                         : s.places == Places::Some   ? tr("Places available")
                         : s.places == Places::Few    ? tr("A few places left")
                         : s.places == Places::Full   ? tr("Full")
                                                      : QString();
    const QString signUp = s.signUp == SignUp::Unavailable ? tr("Not reachable right now")
                         : s.signUp == SignUp::Closed      ? tr("Sign-up closed")
                         : s.approval                      ? tr("Sign-up with approval")
                                                           : tr("Open sign-up");
    // How to join a full server helps nobody, nor do the places of a closed one.
    const QStringList joining = s.places == Places::Full    ? QStringList{places}
                              : s.signUp != SignUp::Open    ? QStringList{signUp}
                              : places.isEmpty()            ? QStringList{signUp}
                                                            : QStringList{signUp, places};
    return {
        {QStringLiteral("domain"), s.domain},
        {QStringLiteral("name"), s.name},
        {QStringLiteral("description"), s.description},
        {QStringLiteral("about"), s.about},
        {QStringLiteral("languages"), languages.join(QStringLiteral(", "))},
        {QStringLiteral("country"), countryName(s.hostedIn)},
        {QStringLiteral("joining"), joining.join(QStringLiteral(" · "))},
        {QStringLiteral("bluesky"), s.bluesky ? tr("Works with Bluesky") : tr("No Bluesky")},
        {QStringLiteral("joinable"), s.joinable()},
        {QStringLiteral("suggested"), suggested},
        {QStringLiteral("operatorName"), s.operatorName},
        {QStringLiteral("minimumAge"), s.minimumAge},
        {QStringLiteral("hasTerms"), s.terms.has_value()},
        {QStringLiteral("hasPrivacy"), s.privacy.has_value()},
    };
}

void ServerDirectory::setBlueskyOnly(bool on)
{
    if (blueskyOnly_ == on) {
        return;
    }
    blueskyOnly_ = on;
    arrange();
    Q_EMIT filterChanged();
}

const DirectoryServer* ServerDirectory::server(const QString& domain) const
{
    const auto it = std::ranges::find(all_, domain, &DirectoryServer::domain);
    return it == all_.end() ? nullptr : &*it;
}

// ---- One server ----------------------------------------------------------

void ServerDirectory::unchoose()
{
    ++choice_;
    asking_.clear();
    confirmed_.clear();
    signUpPage_.clear();
    chooseError_.clear();
    full_.clear();
    Q_EMIT changed();
}

void ServerDirectory::choose(const QString& domain)
{
    const DirectoryServer* chosen = server(domain);
    if (chosen == nullptr || !chosen->joinable()) {
        return;
    }
    unchoose();
    asking_ = domain;
    Q_EMIT changed();
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(domain);
    url.setPath(QStringLiteral("/api/v2/instance"));
    QNetworkRequest request = plainRequest(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    fetch(request, kLargestInstance, [this, choice = choice_, domain, name = chosen->name](
                                         const std::optional<QByteArray>& answer) {
        if (choice != choice_) {
            return;
        }
        asking_.clear();
        const QJsonObject registrations =
            QJsonDocument::fromJson(answer.value_or(QByteArray())).object().value(u"registrations").toObject();
        const QJsonValue enabled = registrations.value(u"enabled");
        if (!enabled.isBool()) {
            chooseError_ = tr("%1 did not answer. Try again, or choose another server.").arg(name);
        } else if (!enabled.toBool()) {
            closed_.insert(domain);
            full_ = tr("%1 is full by now. Please choose another server.").arg(name);
            arrange();
        } else {
            confirmed_ = domain;
            const auto page = models::httpsAddress(registrations.value(u"url").toString());
            if (page && page->host() == domain && page->port(443) == 443) {
                signUpPage_ = *page;
            }
        }
        Q_EMIT changed();
    });
}

void ServerDirectory::createAccount()
{
    if (!signUpPage_.isEmpty()) {
        opener_(signUpPage_);
    }
}

void ServerDirectory::openTerms(const QString& domain)
{
    if (const DirectoryServer* s = server(domain); s != nullptr && s->terms) {
        opener_(*s->terms);
    }
}

void ServerDirectory::openPrivacy(const QString& domain)
{
    if (const DirectoryServer* s = server(domain); s != nullptr && s->privacy) {
        opener_(*s->privacy);
    }
}

void ServerDirectory::openWebsite()
{
    opener_(QUrl(QString::fromLatin1(kWebsite)));
}

}  // namespace aloha::ui
