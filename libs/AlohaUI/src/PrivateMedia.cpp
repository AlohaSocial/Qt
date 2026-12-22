// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/PrivateMedia.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUuid>

namespace aloha::ui::privatemedia {

QString folder()
{
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                             .filePath(QStringLiteral("outgoing-media"));
    QDir().mkpath(path);
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                    | QFileDevice::ExeOwner);
    return path;
}

QString newFile(const QString& suffix)
{
    const QString path = QDir(folder()).filePath(
        QUuid::createUuid().toString(QUuid::WithoutBraces) + u'.' + suffix);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly,
                   QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        return {};
    }
    return path;
}

bool isOurs(const QUrl& file)
{
    return file.isLocalFile() && QFileInfo(file.toLocalFile()).absolutePath() == QDir(folder()).absolutePath();
}

void sweep(const QSet<QString>& keep)
{
    const QDir dir(folder());
    for (const QFileInfo& file : dir.entryInfoList(QDir::Files | QDir::Hidden)) {
        if (!keep.contains(file.absoluteFilePath())) {
            QFile::remove(file.absoluteFilePath());
        }
    }
}

}  // namespace aloha::ui::privatemedia
