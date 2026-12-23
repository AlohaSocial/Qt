// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/html/LinkSafety.h"

#include <QStringList>

#include <algorithm>

namespace aloha::html {
namespace {

std::optional<QString> hostLike(QStringView candidate)
{
    const QList<QStringView> labels = candidate.split(u'.');
    if (labels.size() < 2) {
        return std::nullopt;
    }
    for (const QStringView label : labels) {
        if (label.isEmpty()
            || !std::all_of(label.begin(), label.end(),
                            [](QChar c) { return c.isLetterOrNumber() || c == u'-'; })) {
            return std::nullopt;
        }
    }
    // A top-level domain is letters: "v2.0" and "3.14" are not hosts.
    const QStringView tld = labels.last();
    if (tld.size() < 2
        || (!tld.startsWith(u"xn--", Qt::CaseInsensitive)
            && !std::all_of(tld.begin(), tld.end(), [](QChar c) { return c.isLetter(); }))) {
        return std::nullopt;
    }
    return candidate.toString().toLower();
}

/// One spelling per host: lower case, no "www.", internationalised names in
/// their ASCII form, so a look-alike letter is a different host.
QString normalisedHost(QString host)
{
    host = host.toLower();
    if (host.endsWith(u'.')) {
        host.chop(1);
    }
    if (host.startsWith(QLatin1String("www."))) {
        host.remove(0, 4);
    }
    const QString ascii = QString::fromLatin1(QUrl::toAce(host));
    return ascii.isEmpty() ? host : ascii;
}

}  // namespace

std::optional<QString> claimedHost(QStringView text)
{
    QStringView rest = text.trimmed();
    // A handle names its server after the second '@'.
    if (rest.startsWith(u'@')) {
        const QList<QStringView> parts = rest.sliced(1).split(u'@');
        return parts.size() == 2 ? hostLike(parts.at(1)) : std::nullopt;
    }
    if (const qsizetype scheme = rest.indexOf(u"://"); scheme >= 0) {
        const QStringView name = rest.first(scheme);
        if (name.isEmpty()
            || !std::all_of(name.begin(), name.end(), [](QChar c) {
                   return c.isLetterOrNumber() || c == u'+' || c == u'.' || c == u'-';
               })) {
            return std::nullopt;
        }
        rest = rest.sliced(scheme + 3);
    }
    const auto end = std::find_if(rest.begin(), rest.end(), [](QChar c) {
        return c == u'/' || c == u'?' || c == u'#' || c == u':' || c.isSpace();
    });
    return hostLike(rest.first(std::distance(rest.begin(), end)));
}

bool hostMatches(const QString& actual, const QString& claimed)
{
    const QString goes = normalisedHost(actual);
    const QString says = normalisedHost(claimed);
    return goes == says || goes.endsWith(u'.' + says);
}

QString handleFromProfileUrl(const QUrl& url)
{
    const QStringList parts = url.path().split(u'/', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {};
    }
    QString handle = parts.last();
    if (handle.startsWith(u'@')) {
        handle.remove(0, 1);
    }
    if (handle.isEmpty() || handle.contains(u'@') || url.host().isEmpty()) {
        return handle;
    }
    return handle + u'@' + url.host();
}

bool textNamesAccount(QStringView text, const QString& acct, const QUrl& url)
{
    QStringView handle = text.trimmed();
    if (handle.startsWith(u'@')) {
        handle = handle.sliced(1);
    }
    const QList<QStringView> parts = handle.split(u'@');
    const QList<QStringView> expected = QStringView(acct).split(u'@');
    if (parts.size() > 2 || parts.first().isEmpty()
        || parts.first().compare(expected.first(), Qt::CaseInsensitive) != 0) {
        return false;
    }
    if (parts.size() == 1) {
        return true;
    }
    const QString shown = normalisedHost(parts.at(1).toString());
    return (expected.size() == 2 && shown == normalisedHost(expected.at(1).toString()))
           || (!url.host().isEmpty() && shown == normalisedHost(url.host()));
}

LinkPermission linkPermission(const QUrl& url)
{
    if (!url.isValid()) {
        return LinkPermission::Never;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        return url.host().isEmpty() ? LinkPermission::Never : LinkPermission::Open;
    }
    static const QStringList never{
        QString(),                       // a relative link has no target here
        QStringLiteral("alohasocial"),   // the app's own: never driven by a post
        QStringLiteral("file"),
        QStringLiteral("javascript"),
        QStringLiteral("vbscript"),
        QStringLiteral("data"),
        QStringLiteral("blob"),
        QStringLiteral("about"),
        QStringLiteral("qrc"),
        QStringLiteral("filesystem"),
    };
    return never.contains(scheme) ? LinkPermission::Never : LinkPermission::Ask;
}

}  // namespace aloha::html
