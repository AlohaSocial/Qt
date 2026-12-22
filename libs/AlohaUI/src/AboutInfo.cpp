// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AboutInfo.h"

#include "aloha/platform/AppIdentity.h"

#include <QCoreApplication>
#include <QFile>
#include <QSysInfo>
#include <QVariantMap>

namespace aloha::ui {

AboutInfo::AboutInfo(QString mpvVersion, QObject* parent)
    : QObject(parent), mpvVersion_(std::move(mpvVersion))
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

QVariantList AboutInfo::components() const
{
    const auto row = [](const QString& name, const QString& version, const QString& licence,
                        const QString& file) {
        return QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("version"), version},
                           {QStringLiteral("licence"), licence}, {QStringLiteral("file"), file}};
    };
    QVariantList out{
        row(QStringLiteral("Aloha Social"), version(), QStringLiteral("GPL-3.0-or-later"),
            QStringLiteral("GPL-3.0-or-later.txt")),
        row(QStringLiteral("Qt"), qtVersion(), QStringLiteral("LGPL-3.0-only"),
            QStringLiteral("LGPL-3.0-only.txt")),
    };
    if (!mpvVersion_.isEmpty()) {
        out.append(row(QStringLiteral("libmpv"), mpvVersion_, QStringLiteral("LGPL-2.1-or-later"),
                       QStringLiteral("LGPL-2.1-or-later.txt")));
        out.append(row(QStringLiteral("FFmpeg (through libmpv)"), QString(),
                       QStringLiteral("LGPL-2.1-or-later"), QStringLiteral("LGPL-2.1-or-later.txt")));
    }
    return out;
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
