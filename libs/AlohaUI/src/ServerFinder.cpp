// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ServerFinder.h"

#include <QLocale>
#include <QRandomGenerator>

namespace aloha::ui {
namespace {

/// A language is recognised by its own name, whatever the app speaks.
QString languageName(const QString& code)
{
    // For these Qt names a country too: "American English".
    static const QHash<QString, QString> plain{{QStringLiteral("en"), QStringLiteral("English")},
                                               {QStringLiteral("es"), QStringLiteral("español")},
                                               {QStringLiteral("pt"), QStringLiteral("português")}};
    const QLocale locale(code);
    const QString own = plain.value(code, locale.nativeLanguageName());
    return own.isEmpty() || locale.language() == QLocale::C ? code : own;
}

QString languageNames(const QStringList& codes)
{
    QStringList names;
    for (const QString& code : codes) {
        names.append(languageName(code));
    }
    return names.join(QStringLiteral(", "));
}

QString placesText(const network::DirectoryServer& s)
{
    if (s.capacity == u"plenty") {
        return ServerFinder::tr("Plenty of places");
    }
    return s.capacity == u"few" ? ServerFinder::tr("A few places left")
                                : ServerFinder::tr("Places free");
}

QString blueskyText(const network::DirectoryServer& s)
{
    return s.bluesky ? ServerFinder::tr("Works with Bluesky") : ServerFinder::tr("No Bluesky");
}

}  // namespace

ServerFinder::ServerFinder(QNetworkAccessManager* nam, const QString& file, QObject* parent)
    : QObject(parent), directory_(new network::ServerDirectory(nam, file, this)),
      probe_(new network::ServerProbe(nam, this))
{
    connect(directory_, &network::ServerDirectory::ready, this,
            [this](const network::ServerList& list) {
                const QLocale locale;
                offered_ = list.offer(QLocale::languageToCode(locale.language()),
                                      QLocale::territoryToCode(locale.territory()),
                                      *QRandomGenerator::global());
                loading_ = false;
                failed_ = false;
                Q_EMIT changed();
            });
    connect(directory_, &network::ServerDirectory::failed, this, [this] {
        offered_.clear();
        loading_ = false;
        failed_ = true;
        Q_EMIT changed();
    });
}

QString ServerFinder::website()
{
    return QString::fromLatin1(network::ServerDirectory::kWebsite);
}

QString ServerFinder::countryName(const QString& code)
{
    const QLocale::Territory territory = QLocale::codeToTerritory(code);
    if (territory == QLocale::AnyTerritory) {
        return code;
    }
    const QLocale spoken(QLocale().language(), territory);
    if (spoken.territory() == territory && spoken.language() == QLocale().language()) {
        return spoken.nativeTerritoryName();
    }
    return QLocale::territoryToString(territory);
}

void ServerFinder::load()
{
    if (loading_) {
        return;
    }
    loading_ = true;
    failed_ = false;
    Q_EMIT changed();
    directory_->refresh();
}

QVariantList ServerFinder::servers() const
{
    QVariantList out;
    for (const network::DirectoryServer& s : offered_) {
        QStringList facts;
        if (!s.hostingCountry.isEmpty()) {
            facts.append(countryName(s.hostingCountry));
        }
        if (!s.languages.isEmpty()) {
            facts.append(languageNames(s.languages));
        }
        if (!s.operatorName.isEmpty()) {
            facts.append(tr("run by %1").arg(s.operatorName));
        }
        facts.append(placesText(s));
        facts.append(blueskyText(s));
        out.append(QVariantMap{{QStringLiteral("domain"), s.domain},
                               {QStringLiteral("name"), s.name},
                               {QStringLiteral("description"), s.description},
                               {QStringLiteral("facts"), facts.join(QStringLiteral(" · "))}});
    }
    return out;
}

void ServerFinder::show(const QString& domain)
{
    const auto it = std::ranges::find(offered_, domain, &network::DirectoryServer::domain);
    if (it == offered_.end()) {
        return;
    }
    shown_ = *it;
    live_ = Live::Asking;
    instance_ = {};
    const int asked = ++asked_;
    Q_EMIT currentChanged();
    probe_->discover(domain).then(
        this, [this, asked](const network::Result<network::ServerProbe::Outcome>& r) {
            if (asked != asked_) {
                return;
            }
            live_ = r ? Live::Answered : Live::Silent;
            if (r) {
                instance_ = r->instance;
            }
            Q_EMIT currentChanged();
        });
}

void ServerFinder::showList()
{
    ++asked_;
    shown_.reset();
    Q_EMIT currentChanged();
}

QVariantMap ServerFinder::current() const
{
    if (!shown_) {
        return {};
    }
    const network::DirectoryServer& s = *shown_;
    QVariantList rows;
    const auto row = [&rows](const QString& label, const QString& value, const QString& link = {}) {
        if (!value.isEmpty()) {
            rows.append(QVariantMap{{QStringLiteral("label"), label},
                                    {QStringLiteral("value"), value},
                                    {QStringLiteral("link"), link}});
        }
    };
    const auto page = [&row](const QString& label, const QUrl& url) {
        row(label, url.toDisplayString(), url.toString(QUrl::FullyEncoded));
    };

    row(tr("Country"), s.hostingCountry.isEmpty() ? QString() : countryName(s.hostingCountry));
    row(tr("Languages"), languageNames(s.languages));
    QString runBy = s.operatorName;
    if (!runBy.isEmpty() && !s.operatorCountry.isEmpty() && s.operatorCountry != s.hostingCountry) {
        runBy = tr("%1 (%2)", "who runs a server, and their country")
                    .arg(s.operatorName, countryName(s.operatorCountry));
    }
    row(tr("Run by"), runBy);
    page(tr("Website"), s.operatorWebsite);
    switch (live_) {
    case Live::Asking:
        row(tr("Contact"), tr("Asking the server…"));
        break;
    case Live::Silent:
        row(tr("Contact"), tr("The server does not answer right now."));
        break;
    case Live::Answered:
        if (!instance_.contactEmail.isEmpty()) {
            row(tr("Contact"), instance_.contactEmail);
        } else if (instance_.contactAccount) {
            row(tr("Contact"), u'@' + instance_.contactAccount->acct);
        }
        break;
    }
    QStringList accounts{placesText(s)};
    if (s.approval) {
        accounts.append(tr("the moderators approve each new account"));
    }
    if (s.emailRequired) {
        accounts.append(tr("you need an email address"));
    }
    row(tr("Free accounts"), accounts.join(QStringLiteral(" · ")));
    row(tr("Bluesky"), blueskyText(s));
    if (s.minimumAge > 0) {
        row(tr("Minimum age"), QLocale().toString(s.minimumAge));
    }
    if (s.storageMegabytes > 0) {
        row(tr("Storage"), QLocale().formattedDataSize(qint64{s.storageMegabytes} * 1'000'000, 1,
                                                       QLocale::DataSizeSIFormat));
    }
    if (s.moderators > 0) {
        QString text = tr("%n moderator(s)", nullptr, s.moderators);
        if (s.responseHours > 0) {
            text += QStringLiteral(" · ") + tr("usually answer within %n hour(s)", nullptr, s.responseHours);
        }
        row(tr("Moderation"), text);
    }
    page(tr("Terms"), s.termsUrl);
    page(tr("Privacy"), s.privacyUrl);

    QStringList rules;
    for (const models::InstanceRule& rule : instance_.rules) {
        rules.append(rule.text);
    }
    return {{QStringLiteral("domain"), s.domain},
            {QStringLiteral("name"), s.name},
            {QStringLiteral("about"), s.longDescription.isEmpty() ? s.description : s.longDescription},
            {QStringLiteral("rows"), rows},
            {QStringLiteral("rules"), rules.isEmpty() ? s.rules : rules},
            {QStringLiteral("closed"), live_ == Live::Answered
                 && (!instance_.registrationsEnabled || instance_.registrationUrl.isEmpty())}};
}

}  // namespace aloha::ui
