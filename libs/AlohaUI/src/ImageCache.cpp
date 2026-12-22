// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ImageCache.h"

#include "aloha/network/NetworkManager.h"

#include <QDir>
#include <QDirIterator>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QStandardPaths>

namespace aloha::ui {

QString ImageCacheFactory::directory()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/images");
}

QNetworkAccessManager* ImageCacheFactory::create(QObject* parent)
{
    auto* nam = network::makeNetworkManager(parent);
    // One cache per manager (the engine makes one per loader thread), over
    // one directory: QNetworkDiskCache keeps each entry in its own file.
    auto* cache = new QNetworkDiskCache(nam);
    cache->setCacheDirectory(directory());
    cache->setMaximumCacheSize(kMaximumBytes);
    nam->setCache(cache);
    return nam;
}

qint64 ImageCacheFactory::size()
{
    qint64 total = 0;
    QDirIterator it(directory(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        total += it.nextFileInfo().size();
    }
    return total;
}

void ImageCacheFactory::clear()
{
    // Removing the files is what QNetworkDiskCache::clear() does too; a
    // manager still holding the directory recreates it on its next write.
    QDir(directory()).removeRecursively();
}

}  // namespace aloha::ui
