// SPDX-License-Identifier: GPL-3.0-or-later
// The files of the mock server's one Nextcloud account, over WebDAV: what
// draft sync needs of it, with sabre/dav's own answers — 405 for a folder
// that is there, 409 for one without a parent, 412 where the file is not the
// one the request names.
#include "aloha/network/testing/MockServer.h"

namespace aloha::network::testing {

std::optional<MockServer::Route> MockServer::davRoute(const QUrl& url, const LoggedRequest& request)
{
    const QString root = QStringLiteral("/remote.php/dav/files/alice/");
    if (!url.path().startsWith(root)) {
        return std::nullopt;
    }
    const QByteArray login = QByteArray::fromBase64(request.authorization.mid(6));
    if (!request.authorization.startsWith("Basic ") || !login.startsWith("alice:") || login == "alice:wrong") {
        return Route{401, QByteArrayLiteral("<d:error xmlns:d=\"DAV:\"/>"), {}, "application/xml"};
    }
    QString path = url.path().mid(root.size());
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    const QString parent = path.section(u'/', 0, -2);
    const auto file = files_.constFind(path);
    const auto etag = [](const QByteArray& bytes) {
        return '"' + QByteArray::number(qHash(bytes), 16) + '"';
    };

    if (request.method == "MKCOL") {
        if (folders_.contains(path)) {
            return Route{405, {}, {}, "application/xml"};
        }
        if (!parent.isEmpty() && !folders_.contains(parent)) {
            return Route{409, {}, {}, "application/xml"};
        }
        folders_.insert(path);
        return Route{201, {}, {}, "text/html"};
    }
    if (request.method == "PROPFIND") {
        if (!folders_.contains(path)) {
            return Route{404, {}, {}, "application/xml"};
        }
        const auto href = [&root](const QString& at) {
            return QUrl(root + at).toEncoded().toStdString();
        };
        std::string xml = "<?xml version=\"1.0\"?><d:multistatus xmlns:d=\"DAV:\"><d:response><d:href>" + href(path)
                          + "/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype>"
                            "</d:prop></d:propstat></d:response>";
        for (auto it = files_.cbegin(); it != files_.cend(); ++it) {
            if (it.key().section(u'/', 0, -2) == path) {
                xml += "<d:response><d:href>" + href(it.key()) + "</d:href><d:propstat><d:prop><d:getetag>&quot;"
                       + etag(it.value()).replace('"', "").toStdString()
                       + "&quot;</d:getetag><d:resourcetype/></d:prop></d:propstat></d:response>";
            }
        }
        return Route{207, QByteArray::fromStdString(xml + "</d:multistatus>"), {}, "application/xml"};
    }
    if (request.method == "PUT") {
        if (!folders_.contains(parent)) {
            return Route{409, {}, {}, "application/xml"};
        }
        if ((request.ifNoneMatch == "*" && file != files_.cend())
            || (!request.ifMatch.isEmpty() && (file == files_.cend() || etag(*file) != request.ifMatch))) {
            return Route{412, {}, {}, "application/xml"};
        }
        const bool there = file != files_.cend();
        files_.insert(path, request.body);
        Route route{there ? 204 : 201, {}};
        route.etag = etag(request.body);
        return route;
    }
    if (file == files_.cend()) {
        return Route{404, {}, {}, "application/xml"};
    }
    if (request.method == "DELETE") {
        files_.remove(path);
        return Route{204, {}};
    }
    Route route{200, *file};
    route.etag = etag(*file);
    return route;
}

}  // namespace aloha::network::testing
