// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §4 — what the cache keeps, and the pass that takes the rest away. It
// runs on a worker with its own connection some time after the start, never
// on the way to the first picture.

#include "aloha/store/Database.h"

#include <QHash>
#include <QString>

#include <atomic>

namespace aloha::store {

struct CachePolicy {
    int homeEntries  = 500;
    int otherEntries = 200;
    /// A list nobody has opened for this long goes altogether.
    int unusedListDays = 30;
    /// A post no list shows any more.
    int orphanDays = 7;
    /// Rows a list on screen holds right now ("<account>\n<timeline key>"):
    /// what a person has scrolled to is not taken from under them.
    QHash<QString, int> shown;

    [[nodiscard]] static QString shownKey(const QString& accountId, const QString& timelineKey)
    {
        return accountId + u'\n' + timelineKey;
    }
};

struct MaintenanceReport {
    /// PRAGMA quick_check found nothing. When it did, the file is marked and
    /// replaced at the next start, and the database's handler is told.
    bool healthy = true;
    int entriesRemoved  = 0;
    int statusesRemoved = 0;
};

/// Checks the file, then prunes in small transactions so a write from the
/// main thread never waits noticeably. Call it on a worker thread; the
/// connection it opens is closed again before it returns. `cancelled` ends
/// it between two transactions.
MaintenanceReport maintain(Database&, const CachePolicy&, const std::atomic_bool& cancelled);

}  // namespace aloha::store
