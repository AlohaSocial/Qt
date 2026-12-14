// SPDX-License-Identifier: GPL-3.0-or-later
// G115 — the system takes the shortcut and gives it back.
#include "aloha/platform/GlobalShortcut.h"

#include <QGuiApplication>
#include <QTest>

using aloha::platform::GlobalShortcut;

class TestGlobalShortcut : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void registersAndReleases()
    {
        auto shortcut = GlobalShortcut::create();
        QVERIFY(!shortcut->keyText().isEmpty());
        if (!shortcut->available()) {
            QSKIP("no global shortcut service on this system");
        }
        if (!shortcut->setEnabled(true)) {
            QSKIP("another app holds the key");
        }
        QVERIFY(shortcut->setEnabled(true));   // idempotent
        QVERIFY(shortcut->setEnabled(false));
    }
};

QTEST_MAIN(TestGlobalShortcut)
#include "tst_GlobalShortcut.moc"
