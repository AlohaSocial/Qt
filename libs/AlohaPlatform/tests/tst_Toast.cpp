// SPDX-License-Identifier: GPL-3.0-or-later
// 09 §2 — the document a Windows toast is drawn from. Windows shows nothing
// at all when it does not parse, and names and posts come from strangers.
#include "ToastXml.h"

#include <QTest>
#include <QXmlStreamReader>

using aloha::platform::DesktopNotification;
using aloha::platform::toastTag;
using aloha::platform::toastXml;

class ToastTest : public QObject {
    Q_OBJECT

    static DesktopNotification sample()
    {
        DesktopNotification n;
        n.key = QStringLiteral("mention:1");
        n.title = QStringLiteral("Kai mentioned you");
        n.body = QStringLiteral("Hello");
        return n;
    }

    // The text elements, or nothing when the document is not well formed.
    static QStringList texts(const QString& xml)
    {
        QStringList out;
        QXmlStreamReader reader(xml);
        while (!reader.atEnd()) {
            if (reader.readNextStartElement()) {
                if (reader.name() == QLatin1String("text")) {
                    out << reader.readElementText();
                }
            } else if (!reader.hasError() && reader.tokenType() == QXmlStreamReader::EndDocument) {
                break;
            }
        }
        return reader.hasError() ? QStringList() : out;
    }

private Q_SLOTS:
    void saysWhoAndWhat()
    {
        DesktopNotification n = sample();
        n.subtitle = QStringLiteral("@me@example.org");
        QCOMPARE(texts(toastXml(n)),
                 QStringList({QStringLiteral("Kai mentioned you"), QStringLiteral("Hello"),
                              QStringLiteral("@me@example.org")}));
    }
    void aStrangersTextIsOnlyText()
    {
        DesktopNotification n = sample();
        const QString nasty =
            QStringLiteral("</text><image src=\"http://evil.example/x\"/> & 'more'");
        n.title = nasty;
        n.body = nasty;
        QCOMPARE(texts(toastXml(n)), QStringList({nasty, nasty}));
    }
    void charactersXmlRefusesAreLeftOut()
    {
        DesktopNotification n = sample();
        n.title = QStringLiteral("a") + QChar(0x01) + QChar(0x0B) + QChar(0xFFFF) + QChar(0xD83D)
            + QStringLiteral("b");
        n.body = QStringLiteral("two\nlines \U0001F33A");
        QCOMPARE(texts(toastXml(n)),
                 QStringList({QStringLiteral("ab"), QStringLiteral("two\nlines \U0001F33A")}));
    }
    void onlyUrgentOnesMakeASound()
    {
        DesktopNotification n = sample();
        QVERIFY(toastXml(n).contains(QLatin1String("silent=\"true\"")));
        n.urgent = true;
        QVERIFY(!toastXml(n).contains(QLatin1String("silent")));
    }
    void buttonsAndAFieldToAnswerIn()
    {
        DesktopNotification n = sample();
        QVERIFY(!toastXml(n).contains(QLatin1String("<actions>")));
        n.actions = {{QStringLiteral("reply"), QStringLiteral("Reply"), true,
                      QStringLiteral("Your \"answer\""), QStringLiteral("Send")},
                     {QStringLiteral("like"), QStringLiteral("Like <3"), false, {}, {}}};
        QStringList seen;
        QXmlStreamReader reader(toastXml(n));
        while (!reader.atEnd()) {
            if (reader.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }
            const auto a = reader.attributes();
            if (reader.name() == QLatin1String("input")) {
                seen << a.value(QLatin1String("id")).toString() + u'|' + a.value(QLatin1String("placeHolderContent")).toString();
            } else if (reader.name() == QLatin1String("action")) {
                seen << a.value(QLatin1String("arguments")).toString() + u'|' + a.value(QLatin1String("content")).toString() + u'|'
                        + a.value(QLatin1String("hint-inputId")).toString();
            }
        }
        QVERIFY(!reader.hasError());
        QCOMPARE(seen, (QStringList{QStringLiteral("reply|Your \"answer\""), QStringLiteral("reply|Send|reply"),
                                    QStringLiteral("like|Like <3|")}));
    }
    void moreButtonsThanWindowsTakesAreLeftOut()
    {
        DesktopNotification n = sample();
        for (int i = 0; i < 8; ++i) {
            n.actions.append({QString::number(i), QString::number(i), false, {}, {}});
        }
        QCOMPARE(toastXml(n).count(QLatin1String("<action ")), 5);
    }
    void tagsAreShortAndTellKeysApart()
    {
        const QString key(300, u'k');
        QVERIFY(toastTag(key).size() <= 64);
        QCOMPARE(toastTag(key), toastTag(key));
        QVERIFY(toastTag(key) != toastTag(key + u'k'));
    }
};

QTEST_GUILESS_MAIN(ToastTest)
#include "tst_Toast.moc"
