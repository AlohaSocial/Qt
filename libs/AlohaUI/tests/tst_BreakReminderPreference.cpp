// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §10 / §12 — the break reminder's length as each person's own setting:
// held by an Aloha Social server where it keeps one, on the device per
// account everywhere else; optimistic writes with a revert; the Settings
// choices. Against MockServer, so the server routes are the real ones.

#include <QTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "aloha/network/ApiClient.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/ui/BreakReminderPreference.h"

using namespace aloha::ui;
using aloha::network::ApiClient;
using aloha::network::testing::MockServer;

class TestBreakReminderPreference : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    std::unique_ptr<QSettings> store_;

    struct Rig {
        std::unique_ptr<MockServer> server;
        std::unique_ptr<ApiClient> client;
        std::unique_ptr<BreakReminderPreference> preference;
    };

    [[nodiscard]] Rig makeRig(MockServer::Flavour flavour)
    {
        Rig rig;
        rig.server = std::make_unique<MockServer>(flavour);
        rig.client = std::make_unique<ApiClient>();
        rig.client->setNetworkAccessManager(rig.server.get());
        rig.client->setApiBase(rig.server->expectedApiBase());
        rig.preference = std::make_unique<BreakReminderPreference>(store_.get());
        return rig;
    }

    /// Lets every queued mock reply and continuation run.
    static void settle(const BreakReminderPreference& preference)
    {
        QTRY_VERIFY_WITH_TIMEOUT(!preference.saving(), 2000);
        QTest::qWait(50);
    }

private slots:
    void init()
    {
        QVERIFY(dir_.isValid());
        store_ = std::make_unique<QSettings>(dir_.filePath(QStringLiteral("pref.ini")),
                                             QSettings::IniFormat);
        store_->clear();
    }

    void cleanup() { store_.reset(); }

    // ---- Where the value lives --------------------------------------------

    void anAlohaServerProvidesTheValue()
    {
        Rig rig = makeRig(MockServer::Flavour::NextcloudNoRewrite);
        rig.server->setBreakReminderMinutes(45);
        QSignalSpy minutes(rig.preference.get(), &BreakReminderPreference::minutesChanged);
        rig.preference->setAccount(QStringLiteral("acct-1"), rig.client.get());
        QTRY_COMPARE(rig.preference->minutes(), 45);
        QVERIFY(rig.preference->storedOnServer());
        QVERIFY(minutes.count() >= 1);
        // Remembered, so the next launch starts from it before the network.
        QCOMPARE(store_->value(QStringLiteral("accounts/acct-1/breakReminder/minutes")).toInt(),
                 45);
    }

    void theLastKnownServerValueIsThereBeforeTheNetworkAnswers()
    {
        store_->setValue(QStringLiteral("accounts/acct-1/breakReminder/minutes"), 60);
        store_->setValue(QStringLiteral("accounts/acct-1/breakReminder/storage"),
                         QStringLiteral("server"));
        Rig rig = makeRig(MockServer::Flavour::NextcloudRewritten);
        rig.server->setBreakReminderMinutes(90);
        rig.preference->setAccount(QStringLiteral("acct-1"), rig.client.get());
        QCOMPARE(rig.preference->minutes(), 60);   // synchronously
        QTRY_COMPARE(rig.preference->minutes(), 90);
    }

    void anotherServerKeepsItOnTheDevicePerAccount()
    {
        Rig rig = makeRig(MockServer::Flavour::Mastodon43);
        rig.preference->setAccount(QStringLiteral("acct-a"), rig.client.get());
        QTRY_COMPARE(rig.preference->storage(), BreakReminderPreference::Storage::Device);
        QCOMPARE(rig.preference->minutes(), 30);   // never chosen: the default

        rig.preference->setMinutes(15);
        QCOMPARE(rig.preference->minutes(), 15);
        QCOMPARE(store_->value(QStringLiteral("accounts/acct-a/breakReminder/minutes")).toInt(),
                 15);
        // Nothing was written to the server for it.
        QVERIFY(rig.server->lastRequestMethod() != QByteArrayLiteral("PATCH"));

        rig.preference->setAccount(QStringLiteral("acct-b"), rig.client.get());
        QCOMPARE(rig.preference->minutes(), 30);
        rig.preference->setAccount(QStringLiteral("acct-a"), rig.client.get());
        QCOMPARE(rig.preference->minutes(), 15);
        settle(*rig.preference);
        QCOMPARE(rig.preference->minutes(), 15);
    }

    void withNobodySignedInItStaysOnTheDevice()
    {
        BreakReminderPreference preference(store_.get());
        preference.setAccount(QStringLiteral("local-public"), nullptr);
        QCOMPARE(preference.minutes(), 30);
        preference.setMinutes(0);
        QCOMPARE(preference.minutes(), 0);
        QVERIFY(!preference.saving());
    }

    // ---- Writing ----------------------------------------------------------

    void aChangeShowsAtOnceAndIsPatchedToTheServer()
    {
        Rig rig = makeRig(MockServer::Flavour::NextcloudRewritten);
        rig.preference->setAccount(QStringLiteral("acct-1"), rig.client.get());
        QTRY_VERIFY(rig.preference->storedOnServer());

        rig.preference->setMinutes(60);
        // Optimistic: before the server has said anything.
        QCOMPARE(rig.preference->minutes(), 60);
        QVERIFY(rig.preference->saving());
        settle(*rig.preference);

        QCOMPARE(rig.server->lastRequestMethod(), QByteArrayLiteral("PATCH"));
        QVERIFY(rig.server->requestLog().last().endsWith(
            QStringLiteral("/api/v1/social/break_reminder")));
        const QJsonObject sent{{QStringLiteral("minutes"), 60}};
        QCOMPARE(QJsonDocument::fromJson(rig.server->lastRequestBody()).object(), sent);
        QCOMPARE(rig.server->breakReminderMinutes(), 60);
        QCOMPARE(rig.preference->minutes(), 60);
        QVERIFY(rig.preference->errorText().isEmpty());
    }

    void aRefusedChangeIsPutBackWithAShortMessage()
    {
        Rig rig = makeRig(MockServer::Flavour::NextcloudRewritten);
        rig.server->setBreakReminderMinutes(45);
        rig.preference->setAccount(QStringLiteral("acct-1"), rig.client.get());
        QTRY_COMPARE(rig.preference->minutes(), 45);

        rig.server->setRefuseBreakReminderWrites(true);
        QSignalSpy error(rig.preference.get(), &BreakReminderPreference::errorChanged);
        rig.preference->setMinutes(90);
        QCOMPARE(rig.preference->minutes(), 90);
        settle(*rig.preference);

        QCOMPARE(rig.preference->minutes(), 45);
        QVERIFY(!rig.preference->errorText().isEmpty());
        QCOMPARE(error.count(), 1);
        QCOMPARE(store_->value(QStringLiteral("accounts/acct-1/breakReminder/minutes")).toInt(),
                 45);

        // The next change clears the message.
        rig.server->setRefuseBreakReminderWrites(false);
        rig.preference->setMinutes(15);
        QVERIFY(rig.preference->errorText().isEmpty());
        settle(*rig.preference);
        QCOMPARE(rig.preference->minutes(), 15);
    }

    void outOfRangeIsIgnored()
    {
        BreakReminderPreference preference(store_.get());
        preference.setAccount(QStringLiteral("a"), nullptr);
        preference.setMinutes(-1);
        preference.setMinutes(1441);
        QCOMPARE(preference.minutes(), 30);
    }

    // ---- The Settings choice ----------------------------------------------

    void theChoicesAreThePresetsInOrder()
    {
        BreakReminderPreference preference(store_.get());
        preference.setAccount(QStringLiteral("a"), nullptr);
        const QVariantList choices = preference.choices();
        QStringList labels;
        QList<int> values;
        for (const QVariant& c : choices) {
            labels << c.toMap().value(QStringLiteral("label")).toString();
            values << c.toMap().value(QStringLiteral("minutes")).toInt();
        }
        QCOMPARE(values, (QList<int>{0, 15, 30, 45, 60, 90, 120}));
        QCOMPARE(labels, (QStringList{QStringLiteral("Off"), QStringLiteral("15 minutes"),
                                      QStringLiteral("30 minutes"),
                                      QStringLiteral("45 minutes"), QStringLiteral("1 hour"),
                                      QStringLiteral("1.5 hours"), QStringLiteral("2 hours")}));
        QCOMPARE(preference.currentIndex(), 2);   // 30 minutes
    }

    void aValueSetElsewhereIsShownNotSnapped()
    {
        Rig rig = makeRig(MockServer::Flavour::NextcloudRewritten);
        rig.server->setBreakReminderMinutes(20);
        rig.preference->setAccount(QStringLiteral("acct-1"), rig.client.get());
        QTRY_COMPARE(rig.preference->minutes(), 20);

        const QVariantList choices = rig.preference->choices();
        QCOMPARE(choices.size(), 8);
        QCOMPARE(choices.at(2).toMap().value(QStringLiteral("minutes")).toInt(), 20);
        QVERIFY(choices.at(2).toMap().value(QStringLiteral("label")).toString()
                    .startsWith(QStringLiteral("20 minute")));
        QCOMPARE(rig.preference->currentIndex(), 2);

        // Picking a preset drops the extra entry again.
        rig.preference->setMinutes(30);
        QCOMPARE(rig.preference->choices().size(), 7);
        QCOMPARE(rig.preference->currentIndex(), 2);
    }
};

QTEST_GUILESS_MAIN(TestBreakReminderPreference)
#include "tst_BreakReminderPreference.moc"
