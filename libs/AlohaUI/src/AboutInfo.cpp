// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AboutInfo.h"

#include "aloha/platform/AppIdentity.h"
#include "aloha/platform/SignatureVerifier.h"

#include <QCoreApplication>
#include <QFile>
#include <QSysInfo>
#include <QVariantMap>

namespace aloha::ui {

AboutInfo::AboutInfo(std::function<QList<Library>()> media, QObject* parent)
    : QObject(parent), media_(std::move(media))
{
}

QString AboutInfo::version() const
{
    return QCoreApplication::applicationVersion();
}

QString AboutInfo::qtVersion() const
{
    return QString::fromLatin1(qVersion());
}

QString AboutInfo::platform() const
{
    return QSysInfo::prettyProductName() + QStringLiteral(" · ") + QSysInfo::currentCpuArchitecture();
}

QString AboutInfo::sourceUrl() const
{
    // docs/03 §4 — also the website the app registers with servers.
    return QString::fromLatin1(platform::kRepositoryUrl);
}

QString AboutInfo::issueUrl() const
{
    return sourceUrl() + QStringLiteral("/issues/new");
}

QString AboutInfo::licenceFile(const QString& spdx)
{
    if (spdx.startsWith(QLatin1String("LGPL-2"))) {
        return QStringLiteral("LGPL-2.1-or-later.txt");
    }
    if (spdx.startsWith(QLatin1String("LGPL-3"))) {
        return QStringLiteral("LGPL-3.0-only.txt");
    }
    if (spdx.startsWith(QLatin1String("Apache-2"))) {
        return QStringLiteral("Apache-2.0.txt");
    }
    return QStringLiteral("GPL-3.0-or-later.txt");
}

QVariantList AboutInfo::components() const
{
    if (!components_.isEmpty()) {
        return components_;
    }
    QList<Library> all{{QStringLiteral("Aloha Social"), version(), QStringLiteral("GPL-3.0-or-later")},
                       {QStringLiteral("Qt"), qtVersion(), QStringLiteral("LGPL-3.0-only")},
                       {QStringLiteral("OpenSSL"), platform::SignatureVerifier::libraryVersion(),
                        QStringLiteral("Apache-2.0")}};
    if (media_) {
        all += media_();
    }
    for (const Library& library : std::as_const(all)) {
        components_.append(QVariantMap{{QStringLiteral("name"), library.name},
                                       {QStringLiteral("version"), library.version},
                                       {QStringLiteral("licence"), library.licence},
                                       {QStringLiteral("file"), licenceFile(library.licence)}});
    }
    return components_;
}

QString AboutInfo::licenceText(const QString& file) const
{
    if (file.contains(u'/') || file.contains(QLatin1String(".."))) {
        return {};
    }
    QFile f(QStringLiteral(":/licenses/") + file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

}  // namespace aloha::ui
