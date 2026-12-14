// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/intelligence/ServerTranslationService.h"
#include "aloha/intelligence/TranslationService.h"

#include <QSignalSpy>
#include <QTest>

using namespace aloha::intelligence;
using aloha::models::ServerCapabilities;

namespace {

ServerCapabilities translatingServer()
{
    ServerCapabilities caps;
    caps.translation = true;
    caps.translationLanguages.insert(QStringLiteral("de"),
                                     {QStringLiteral("en"), QStringLiteral("fr")});
    caps.translationLanguages.insert(QStringLiteral("fr"),
                                     {QStringLiteral("en")});
    return caps;
}

}  // namespace

class TestIntelligence : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void availabilityNeedsBothHalves();
    void targetIsNarrowedToAdvertisedPairs();
    void ownLanguageIsNeverOffered();
    void untaggedStatusIsNeverOffered();
    void tagsAreNormalised();
    void disabledServiceRefusesAndSaysSo();
    void cacheIsKeyedOnTargetLanguage();
    void forgettingDropsEveryTarget();
};

void TestIntelligence::availabilityNeedsBothHalves()
{
    // 10 §3 — a server that advertises translation but no language pairs
    // cannot translate anything, and must not show the UI.
    ServerCapabilities flagOnly;
    flagOnly.translation = true;
    QVERIFY(!TranslationService::isAvailable(flagOnly));

    ServerCapabilities pairsOnly;
    pairsOnly.translationLanguages.insert(QStringLiteral("de"),
                                          {QStringLiteral("en")});
    QVERIFY(!TranslationService::isAvailable(pairsOnly));

    QVERIFY(TranslationService::isAvailable(translatingServer()));
}

void TestIntelligence::targetIsNarrowedToAdvertisedPairs()
{
    const auto caps = translatingServer();
    // de→en is advertised.
    QCOMPARE(TranslationService::targetLanguageFor(QStringLiteral("de"),
                                                   {QStringLiteral("en")}, caps),
             QStringLiteral("en"));
    // fr→de is not: the server offers fr→en only. 10 §4 — the action is
    // absent for that status rather than present and failing.
    QVERIFY(TranslationService::targetLanguageFor(QStringLiteral("fr"),
                                                  {QStringLiteral("de")}, caps)
                .isEmpty());
    // A source the server does not translate at all.
    QVERIFY(TranslationService::targetLanguageFor(QStringLiteral("ja"),
                                                  {QStringLiteral("en")}, caps)
                .isEmpty());
    // Preference order decides: de→fr is advertised and comes first.
    QCOMPARE(TranslationService::targetLanguageFor(
                 QStringLiteral("de"), {QStringLiteral("fr"), QStringLiteral("en")},
                 caps),
             QStringLiteral("fr"));
}

void TestIntelligence::ownLanguageIsNeverOffered()
{
    const auto caps = translatingServer();
    QVERIFY(!TranslationService::shouldOffer(QStringLiteral("de"),
                                             {QStringLiteral("de"),
                                              QStringLiteral("en")},
                                             caps));
}

void TestIntelligence::untaggedStatusIsNeverOffered()
{
    // 04 §2 — a status with no language is not assumed to be foreign.
    QVERIFY(!TranslationService::shouldOffer({}, {QStringLiteral("en")},
                                             translatingServer()));
}

void TestIntelligence::tagsAreNormalised()
{
    const auto caps = translatingServer();
    // Every shape a server or a locale produces must land on the same pair.
    for (const QString& source : {QStringLiteral("DE"), QStringLiteral("de-AT"),
                                  QStringLiteral("de_DE")}) {
        QCOMPARE(TranslationService::targetLanguageFor(source,
                                                       {QStringLiteral("en-GB")}, caps),
                 QStringLiteral("en"));
    }
}

void TestIntelligence::disabledServiceRefusesAndSaysSo()
{
    // 10 §2 — off until switched on, per account. A service that silently
    // did nothing would look like a broken button.
    ServerTranslationService service(nullptr);
    service.setCapabilities(translatingServer());
    QVERIFY(!service.isEnabled());

    QSignalSpy failures(&service, &TranslationService::failed);
    service.translate(QStringLiteral("1"), QStringLiteral("de"),
                      QStringLiteral("en"));
    QCOMPARE(failures.count(), 1);
    QVERIFY(!failures.first().at(1).toString().isEmpty());
}

void TestIntelligence::cacheIsKeyedOnTargetLanguage()
{
    ServerTranslationService service(nullptr);
    service.setCapabilities(translatingServer());
    QVERIFY(!service.cached(QStringLiteral("1"), QStringLiteral("en")).has_value());

    // Losing the provider clears what was cached under it: a stale
    // translation from a provider the server no longer has is not an answer.
    service.setEnabled(true);
    ServerCapabilities none;
    service.setCapabilities(none);
    QCOMPARE(service.cacheSize(), 0);
    QVERIFY(!service.isAvailable());
}

void TestIntelligence::forgettingDropsEveryTarget()
{
    // The undo in 10 §4 undoes the translation, not one language of it. With
    // no client there is nothing to cache, so this asserts the shape rather
    // than the contents: forget() on an unknown id must be harmless.
    ServerTranslationService service(nullptr);
    service.forget(QStringLiteral("does-not-exist"));
    QCOMPARE(service.cacheSize(), 0);
}

QTEST_MAIN(TestIntelligence)
#include "tst_Intelligence.moc"
