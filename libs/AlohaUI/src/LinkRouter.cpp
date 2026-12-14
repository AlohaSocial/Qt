// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/LinkRouter.h"

#include "aloha/html/Parser.h"

#include <QStringList>

namespace aloha::ui {
namespace {

/// Sites people link to every day that are never fediverse servers. Asking
/// the reader's server to resolve them costs a round trip for nothing.
bool isKnownWebHost(const QString& host)
{
    static const QStringList hosts{
        QStringLiteral("youtube.com"),   QStringLiteral("youtu.be"),
        QStringLiteral("medium.com"),    QStringLiteral("tiktok.com"),
        QStringLiteral("instagram.com"), QStringLiteral("twitter.com"),
        QStringLiteral("x.com"),         QStringLiteral("facebook.com"),
        QStringLiteral("substack.com"),  QStringLiteral("github.com"),
        QStringLiteral("linkedin.com"),  QStringLiteral("reddit.com"),
        QStringLiteral("vimeo.com"),     QStringLiteral("soundcloud.com"),
        QStringLiteral("apple.com"),
    };
    for (const QString& known : hosts) {
        if (host == known || host.endsWith(u'.' + known)) {
            return true;
        }
    }
    return false;
}

bool hasFileExtension(const QString& segment)
{
    static const QStringList extensions{
        QStringLiteral(".html"), QStringLiteral(".htm"), QStringLiteral(".php"),
        QStringLiteral(".asp"),  QStringLiteral(".aspx"), QStringLiteral(".pdf"),
        QStringLiteral(".jpg"),  QStringLiteral(".jpeg"), QStringLiteral(".png"),
        QStringLiteral(".gif"),  QStringLiteral(".webp"), QStringLiteral(".svg"),
        QStringLiteral(".mp4"),  QStringLiteral(".mov"),  QStringLiteral(".mp3"),
        QStringLiteral(".m4a"),  QStringLiteral(".zip"),  QStringLiteral(".txt"),
        QStringLiteral(".json"), QStringLiteral(".xml"),  QStringLiteral(".rss"),
    };
    const QString lower = segment.toLower();
    for (const QString& ext : extensions) {
        if (lower.endsWith(ext)) {
            return true;
        }
    }
    return false;
}

QStringList fediversePath(const QUrl& url)
{
    QStringList segments = url.path().split(u'/', Qt::SkipEmptyParts);
    // Nextcloud Social without the rewrite rules serves its pages under
    // /index.php/apps/social/, and with them sometimes under /apps/social/.
    if (!segments.isEmpty() && segments.front() == QLatin1String("index.php")) {
        segments.removeFirst();
    }
    if (segments.size() >= 2 && segments.at(0) == QLatin1String("apps")
        && segments.at(1) == QLatin1String("social")) {
        segments.remove(0, 2);
    }
    return segments;
}

}  // namespace

LinkShape classifyLink(const QUrl& url)
{
    LinkShape shape;
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty()
        || isKnownWebHost(url.host().toLower())) {
        return shape;
    }
    const QStringList s = fediversePath(url);
    if (s.isEmpty()) {
        return shape;
    }
    if (!s.back().startsWith(u'@') && hasFileExtension(s.back())) {
        return shape;
    }
    const QString& first = s.front();
    const auto n = s.size();

    if (first.startsWith(u'@') && first.size() > 1) {
        if (n == 1) {
            shape.kind = LinkShape::Kind::Profile;
        } else if (n == 2) {
            shape.kind = LinkShape::Kind::Post;
        }
    } else if (first == QLatin1String("users")) {
        if (n == 2) {
            shape.kind = LinkShape::Kind::Profile;
        } else if (n == 4 && s.at(2) == QLatin1String("statuses")) {
            shape.kind = LinkShape::Kind::Post;
        }
    } else if (n == 2
               && (first == QLatin1String("notice") || first == QLatin1String("objects")
                   || first == QLatin1String("notes") || first == QLatin1String("w"))) {
        // Pleroma / Akkoma, Misskey and PeerTube's short links.
        shape.kind = LinkShape::Kind::Post;
    } else if (n == 3 && first == QLatin1String("p")) {
        shape.kind = LinkShape::Kind::Post;   // Pixelfed /p/user/id
    } else if (n == 3 && first == QLatin1String("videos")
               && s.at(1) == QLatin1String("watch")) {
        shape.kind = LinkShape::Kind::Post;   // PeerTube
    } else if (n == 2 && first == QLatin1String("tags")) {
        shape.kind = LinkShape::Kind::Hashtag;
        shape.tag = s.at(1);
    }
    return shape;
}

QString normalisedLink(const QUrl& url)
{
    QString path = url.path();
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    return url.host().toLower() + path;
}

LinkRoute routeFromSearch(const QUrl& link, const LinkShape& shape,
                          const QList<models::Status>& statuses,
                          const QList<models::Account>& accounts)
{
    const QString wanted = normalisedLink(link);
    const bool postShaped = shape.kind == LinkShape::Kind::Post;

    for (const models::Status& s : statuses) {
        if ((s.url && normalisedLink(*s.url) == wanted)
            || (!s.uri.isEmpty() && normalisedLink(QUrl(s.uri)) == wanted)) {
            return {LinkRoute::Kind::Thread, s.id};
        }
    }
    for (const models::Account& a : accounts) {
        if (!a.url.isEmpty() && normalisedLink(a.url) == wanted) {
            return {LinkRoute::Kind::Profile, a.id};
        }
    }

    // /@name on host: an account whose acct is name, or name@host.
    const QStringList segments = fediversePath(link);
    if (!postShaped && segments.size() == 1 && segments.front().startsWith(u'@')) {
        const QString handle = segments.front().mid(1);
        const QString full = handle.contains(u'@')
                                 ? handle
                                 : handle + u'@' + link.host().toLower();
        for (const models::Account& a : accounts) {
            if (a.acct.compare(handle, Qt::CaseInsensitive) == 0
                || a.acct.compare(full, Qt::CaseInsensitive) == 0) {
                return {LinkRoute::Kind::Profile, a.id};
            }
        }
    }

    if (statuses.size() == 1 && accounts.isEmpty() && postShaped) {
        // A full-text search can return a post that quotes the address;
        // that post is not the one at the address.
        const QString plain = html::Parser::parseStatus(statuses.front()).plain;
        if (!plain.contains(wanted, Qt::CaseInsensitive)) {
            return {LinkRoute::Kind::Thread, statuses.front().id};
        }
    }
    if (accounts.size() == 1 && statuses.isEmpty() && !postShaped
        && shape.kind != LinkShape::Kind::Web) {
        return {LinkRoute::Kind::Profile, accounts.front().id};
    }
    return {};
}

}  // namespace aloha::ui
