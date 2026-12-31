// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/NotificationDelivery.h"

#include "aloha/ui/DesktopNotifier.h"
#include "aloha/ui/NotificationResponder.h"

#include <QCoreApplication>

#include <algorithm>

namespace aloha::ui {

namespace {

/// The first (or last) digest hour after (or at or before) now.
QDateTime digestTime(const QList<int>& hours, const QDateTime& now, bool next)
{
    const QDateTime local = now.toLocalTime();
    QDateTime found;
    for (int day = -1; day <= 1; ++day) {
        for (const int hour : hours) {
            const QDateTime at(local.date().addDays(day), QTime(std::clamp(hour, 0, 23), 0));
            if (next ? at > local && (!found.isValid() || at < found)
                     : at <= local && (!found.isValid() || at > found)) {
                found = at;
            }
        }
    }
    return found;
}

/// "2 favorites", or "Favorites" while the numbers are off.
QString kindLine(const QString& kind, int count, bool showCounts)
{
    const auto say = [count, showCounts](const char* counted, const char* plain) {
        return showCounts
            ? QCoreApplication::translate("NotificationDelivery", counted, nullptr, count)
            : QCoreApplication::translate("NotificationDelivery", plain);
    };
    if (kind == QLatin1String("follows")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n follows"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "Follows"));
    }
    if (kind == QLatin1String("likes")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n favorites"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "Favorites"));
    }
    if (kind == QLatin1String("boosts")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n boosts"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "Boosts"));
    }
    if (kind == QLatin1String("polls")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n polls"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "Polls"));
    }
    if (kind == QLatin1String("posts")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n new posts"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "New posts"));
    }
    if (kind == QLatin1String("edits")) {
        return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n edits"),
                   QT_TRANSLATE_NOOP("NotificationDelivery", "Edits"));
    }
    return say(QT_TRANSLATE_N_NOOP("NotificationDelivery", "%n notices from your server"),
               QT_TRANSLATE_NOOP("NotificationDelivery", "Notices from your server"));
}

}  // namespace

NotificationDelivery::When NotificationDelivery::whenFor(const DeliveryPlan& plan,
                                                         const models::Notification& n)
{
    if (DesktopNotifier::kindOf(n) == QLatin1String("mentions")) {
        return When::Now;
    }
    if (plan.digest) {
        return When::Digest;
    }
    using K = models::NotificationKind;
    const bool applause = n.kind == K::Favourite || n.kind == K::Reblog || n.kind == K::Follow;
    return plan.hourly && applause ? When::Bundle : When::Now;
}

bool NotificationDelivery::digestDue(const DeliveryPlan& plan, const QDateTime& now)
{
    const QDateTime last = digestTime(plan.digestHours, now, false);
    return last.isValid() && plan.lastDigest.isValid() && plan.lastDigest < last;
}

bool NotificationDelivery::bundleDue(const DeliveryPlan& plan, const QDateTime& now)
{
    // A clock set back must not hold them for longer than the hour.
    return !plan.lastBundle.isValid() || plan.lastBundle > now
        || plan.lastBundle.secsTo(now) >= kBundleSeconds;
}

QDateTime NotificationDelivery::nextDigest(const DeliveryPlan& plan, const QDateTime& now)
{
    return digestTime(plan.digestHours, now, true);
}

platform::DesktopNotification NotificationDelivery::summary(
    const QList<WaitingActivity>& waiting, const QString& keyPrefix, const QString& subtitle,
    bool showCounts)
{
    platform::DesktopNotification out;
    int total = 0;
    QHash<QString, int> perKind;
    NotificationSubject subject;
    for (const WaitingActivity& w : waiting) {
        const int news = std::max(1, w.news);
        total += news;
        perKind[DesktopNotifier::kindOf(w.notification)] += news;
        if (models::isNewerId(w.notification.newestId, subject.newestId)) {
            subject.newestId = w.notification.newestId;
        }
    }
    QStringList lines;
    static const QStringList order{QStringLiteral("likes"), QStringLiteral("boosts"),
                                   QStringLiteral("follows"), QStringLiteral("polls"),
                                   QStringLiteral("posts"), QStringLiteral("edits"),
                                   QStringLiteral("server")};
    for (const QString& kind : order) {
        if (perKind.contains(kind)) {
            lines.append(kindLine(kind, perKind.value(kind), showCounts));
        }
    }
    // Each one stays: the next digest does not replace one not read yet.
    out.key = keyPrefix + u'-' + subject.newestId;
    out.title = QCoreApplication::translate("NotificationDelivery", "%n notifications", nullptr,
                                            total);
    out.body = lines.join(QStringLiteral(" · "));
    out.subtitle = subtitle;
    out.threadId = QStringLiteral("activities");
    out.target = QStringLiteral("activities");
    // The day's mail, not a message: no sound.
    out.urgent = false;
    out.actions = NotificationResponder::actionsFor(false, nullptr);
    out.payload = subject.toPayload();
    return out;
}

}  // namespace aloha::ui
