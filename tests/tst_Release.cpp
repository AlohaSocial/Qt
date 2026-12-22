// SPDX-License-Identifier: GPL-3.0-or-later
// One version: PROJECT_VERSION names the build everywhere, and the AppStream
// metadata's newest release has to be the same one, or a software centre
// offers a version that does not exist.

#include "aloha/platform/AppIdentity.h"

#include <QFile>
#include <QRegularExpression>
#include <QtTest>
#include <QXmlStreamReader>

using namespace aloha;

class ReleaseTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void theVersionIsTheProjects()
    {
        QCOMPARE(platform::appVersion(), QStringLiteral(ALOHA_PROJECT_VERSION));
        QCOMPARE(platform::userAgent(), QByteArray("AlohaSocial/" ALOHA_PROJECT_VERSION " (Qt)"));
    }

    void theMetadataNamesThisRelease()
    {
        QFile file(QStringLiteral(ALOHA_METAINFO));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        QXmlStreamReader xml(&file);
        QString newest;
        QString vcs;
        QString bugs;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }
            if (xml.name() == QLatin1String("release") && newest.isEmpty()) {
                newest = xml.attributes().value(QLatin1String("version")).toString();
            } else if (xml.name() == QLatin1String("url")) {
                const QString type = xml.attributes().value(QLatin1String("type")).toString();
                const QString url = xml.readElementText();
                if (type == QLatin1String("vcs-browser")) {
                    vcs = url;
                } else if (type == QLatin1String("bugtracker")) {
                    bugs = url;
                }
            }
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        QCOMPARE(newest, platform::appVersion());
        QCOMPARE(vcs, QString::fromLatin1(platform::kRepositoryUrl));
        QCOMPARE(bugs, QString::fromLatin1(platform::kRepositoryUrl) + QStringLiteral("/issues"));
    }
};

QTEST_APPLESS_MAIN(ReleaseTest)
#include "tst_Release.moc"
