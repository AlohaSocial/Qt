// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/NetworkManager.h"

#include <QNetworkAccessManager>
#include <QUrl>

namespace aloha::network {
namespace {

int portOf(const QUrl& url)
{
    return url.port(url.scheme() == QLatin1String("https") ? 443 : 80);
}

}  // namespace

QNetworkAccessManager* makeNetworkManager(QObject* parent)
{
    auto* manager = new QNetworkAccessManager(parent);
    manager->setCookieJar(new NoCookieJar(manager));
    manager->setTransferTimeout(kTransferTimeoutMs);
    return manager;
}

bool isSameOrigin(const QUrl& a, const QUrl& b)
{
    return a.scheme().compare(b.scheme(), Qt::CaseInsensitive) == 0
        && a.host().compare(b.host(), Qt::CaseInsensitive) == 0 && portOf(a) == portOf(b);
}

}  // namespace aloha::network
