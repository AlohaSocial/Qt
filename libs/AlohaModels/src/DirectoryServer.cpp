// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/DirectoryServer.h"

#include "aloha/models/SafeText.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <tuple>

namespace aloha::models {
namespace {

constexpr qsizetype kName = 80;
constexpr qsizetype kDescription = 300;
constexpr qsizetype kAbout = 3000;
constexpr qsizetype kLanguages = 10;

QString shortened(QString text, qsizetype longest)
{
    if (text.size() <= longest) {
        return text;
    }
    // Not through the middle of a character of two units.
    if (text.at(longest - 1).isHighSurrogate()) {
        --longest;
    }
    text.truncate(longest);
    return text + u'…';
}

QString line(const QJsonValue& value, qsizetype longest)
{
    return shortened(safeName(value.toString()), longest);
}

/// Several lines, without the control characters between them.
QString paragraphs(const QJsonValue& value, qsizetype longest)
{
    QString text = withoutBidiControls(value.toString(), BidiScope::Controls);
    text.removeIf([](QChar c) { return c.category() == QChar::Other_Control && c != u'\n'; });
    return shortened(text.trimmed(), longest);
}

DirectoryServer::Places placesOf(const QString& capacity)
{
    using Places = DirectoryServer::Places;
    return capacity == QLatin1String("plenty") ? Places::Plenty
         : capacity == QLatin1String("some")   ? Places::Some
         : capacity == QLatin1String("few")    ? Places::Few
         : capacity == QLatin1String("full")   ? Places::Full
                                               : Places::Unknown;
}

bool speaks(const DirectoryServer& server, const QString& language)
{
    return std::ranges::any_of(server.languages, [&](const QString& code) {
        return code.section(u'-', 0, 0) == language;
    });
}

}  // namespace

QString plainHostName(const QString& text)
{
    static const QRegularExpression form(QRegularExpression::anchoredPattern(
        QStringLiteral("(?=.{4,253}\\z)(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\\.)+"
                       "[a-z](?:[a-z0-9-]{0,61}[a-z0-9])")));
    const QString host = text.toLower();
    // toLower() also turns a few letters of other scripts into ASCII ones.
    const bool ascii = std::ranges::all_of(text, [](QChar c) { return c.unicode() < 0x80; });
    return ascii && form.match(host).hasMatch() ? host : QString();
}

std::optional<QUrl> httpsAddress(const QString& text)
{
    const QUrl url(text, QUrl::StrictMode);
    if (!isWebUrl(url) || url.scheme() != QLatin1String("https") || !url.userInfo().isEmpty()) {
        return std::nullopt;
    }
    return url;
}

std::optional<DirectoryServer> DirectoryServer::fromJson(const QJsonObject& o)
{
    DirectoryServer s;
    s.domain = plainHostName(o.value(u"domain").toString());
    if (s.domain.isEmpty()) {
        return std::nullopt;
    }
    s.name = line(o.value(u"name"), kName);
    if (s.name.isEmpty()) {
        s.name = s.domain;
    }
    s.description = line(o.value(u"description"), kDescription);
    s.about = paragraphs(o.value(u"long_description"), kAbout);

    static const QRegularExpression language(
        QRegularExpression::anchoredPattern(QStringLiteral("[a-z]{2,3}(?:-[a-z0-9]{2,8})*")));
    static const QRegularExpression country(QRegularExpression::anchoredPattern(QStringLiteral("[A-Z]{2}")));
    const QJsonArray languages = o.value(u"languages").toArray();
    for (const QJsonValue& value : languages) {
        const QString code = value.toString().toLower();
        if (s.languages.size() < kLanguages && language.match(code).hasMatch() && !s.languages.contains(code)) {
            s.languages.append(code);
        }
    }
    if (const QString code = o.value(u"region").toObject().value(u"hosting").toString().toUpper();
        country.match(code).hasMatch()) {
        s.hostedIn = code;
    }
    s.operatorName = line(o.value(u"operator").toObject().value(u"name"), kName);
    s.minimumAge = std::clamp(o.value(u"min_age").toInt(), 0, 99);
    s.terms = httpsAddress(o.value(u"terms_url").toString());
    s.privacy = httpsAddress(o.value(u"privacy_url").toString());

    const QJsonObject signUp = o.value(u"signup").toObject();
    const QString state = signUp.value(u"state").toString();
    s.signUp = state == QLatin1String("open")          ? SignUp::Open
             : state == QLatin1String("unavailable")   ? SignUp::Unavailable
                                                       : SignUp::Closed;
    s.approval = signUp.value(u"mode").toString() == QLatin1String("approval");
    s.places = placesOf(signUp.value(u"capacity").toString());
    s.bluesky = o.value(u"atproto").toObject().value(u"enabled").toBool();
    s.featured = o.value(u"state").toString() == QLatin1String("featured");
    s.weight = std::clamp(o.value(u"weight").toDouble(1), 0.5, 2.0);
    s.balance = std::clamp(o.value(u"balance").toDouble(1), 0.25, 1.0);
    return s;
}

QList<DirectoryServer> directoryServers(const QJsonArray& entries)
{
    QList<DirectoryServer> out;
    QSet<QString> seen;
    for (const QJsonValue& entry : entries) {
        if (auto server = DirectoryServer::fromJson(entry.toObject()); server && !seen.contains(server->domain)) {
            seen.insert(server->domain);
            out.append(*std::move(server));
        }
    }
    return out;
}

void sortForReader(QList<DirectoryServer>& servers, const QString& language)
{
    const auto rank = [&language](const DirectoryServer& s) {
        return std::tuple(!s.joinable(), !speaks(s, language), !s.featured, -s.weight * s.balance);
    };
    std::ranges::stable_sort(servers, [&rank](const DirectoryServer& a, const DirectoryServer& b) {
        const auto first = rank(a);
        const auto second = rank(b);
        if (first != second) {
            return first < second;
        }
        const int names = a.name.localeAwareCompare(b.name);
        return names != 0 ? names < 0 : a.domain < b.domain;
    });
}

}  // namespace aloha::models
