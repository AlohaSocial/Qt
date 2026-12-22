// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/DesktopNotifier.h"

#include "aloha/ui/FilterEvaluator.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/NotificationResponder.h"

#include <QCoreApplication>

namespace aloha::ui {

QString DesktopNotifier::kindOf(const models::Notification& n)
{
    using K = models::NotificationKind;
    switch (n.kind) {
    case K::Mention:       return QStringLiteral("mentions");
    case K::Follow:
    case K::FollowRequest: return QStringLiteral("follows");
    case K::Favourite:     return QStringLiteral("likes");
    case K::Reblog:        return QStringLiteral("boosts");
    case K::Poll:          return QStringLiteral("polls");
    case K::Status:        return QStringLiteral("posts");
    case K::Update:        return QStringLiteral("edits");
    case K::AdminSignUp:
    case K::AdminReport:
    case K::SeveredRelationships:
    case K::ModerationWarning:
        return QStringLiteral("server");
    case K::Unknown:
        break;
    }
    // Nextcloud Social's own kinds, sorted as Android's channels sort them.
    const QString& raw = n.kindRaw;
    if (raw == QLatin1String("story:comment") || raw == QLatin1String("tagged")) {
        return QStringLiteral("mentions");
    }
    if (raw == QLatin1String("story:react") || raw == QLatin1String("bluesky:repost_liked")) {
        return QStringLiteral("likes");
    }
    if (raw == QLatin1String("bluesky:repost_reposted")) {
        return QStringLiteral("boosts");
    }
    if (raw.startsWith(QLatin1String("bluesky:"))) {
        return QStringLiteral("follows");
    }
    return QStringLiteral("server");
}

bool DesktopNotifier::inQuietHours(int fromHour, int toHour, const QTime& now)
{
    if (fromHour == toHour || !now.isValid()) {
        return false;
    }
    const int hour = now.hour();
    return fromHour < toHour ? hour >= fromHour && hour < toHour
                             : hour >= fromHour || hour < toHour;
}

QString DesktopNotifier::forAccount(const QString& accountId, const QString& target)
{
    return QStringLiteral("account:%1|%2").arg(accountId, target);
}

std::pair<QString, QString> DesktopNotifier::accountAndTarget(const QString& target)
{
    const qsizetype bar = target.indexOf(u'|');
    if (bar < 0 || !target.startsWith(QLatin1String("account:"))) {
        return {QString(), target};
    }
    return {target.sliced(8, bar - 8), target.sliced(bar + 1)};
}

QString DesktopNotifier::targetOf(const models::Notification& n)
{
    // A request is answered at the top of Activities, where the web app
    // keeps them; anything else with a post opens the post, and a follow or
    // a sign-up opens the person.
    const QString opens = notificationOpens(n);
    if (opens == QLatin1String("year") || opens == QLatin1String("report")) {
        return opens;
    }
    // A warning and lost follows are explained from their row in Activities.
    if (n.kind == models::NotificationKind::FollowRequest || opens == QLatin1String("warning")
        || opens == QLatin1String("severed")) {
        return QStringLiteral("activities");
    }
    if (n.status) {
        return QStringLiteral("status:") + n.status->id;
    }
    if (const models::Account* a = n.primaryAccount(); a != nullptr && !a->id.isEmpty()) {
        return QStringLiteral("profile:") + a->id;
    }
    return QStringLiteral("activities");
}

platform::DesktopNotification DesktopNotifier::present(const models::Notification& n,
                                                       const QString& subtitle,
                                                       const QList<models::FilterV2>& filters,
                                                       bool showCounts)
{
    platform::DesktopNotification out;
    out.key = n.id;
    out.title = notificationSummary(n, showCounts);
    out.subtitle = subtitle;
    if (n.status) {
        // A content warning or a filter's name stands in for the words it
        // covers: a banner is not the place to read past it.
        QString body = previewText(*n.status, notificationVerdict(filters, *n.status));
        if (body.size() > 200) {
            body = body.left(199).trimmed() + QChar(0x2026);
        }
        out.body = body;
        out.threadId = n.status->id;
    } else {
        out.body = notificationDetail(n);
        // The account of a warning or of lost follows is the reader's own.
        const QString opens = notificationOpens(n);
        if (const models::Account* a = n.primaryAccount();
            a != nullptr && out.body.isEmpty() && opens == QLatin1String("profile")) {
            out.body = QLatin1Char('@') + a->acct;
        }
        out.threadId = n.id;
    }
    out.target = targetOf(n);
    using K = models::NotificationKind;
    out.urgent = n.kind == K::Mention || n.kind == K::FollowRequest
              || n.kind == K::ModerationWarning;
    out.actions = NotificationResponder::actionsFor(n.kind == K::Mention,
                                                    n.status ? &*n.status : nullptr);
    NotificationSubject subject;
    subject.newestId = n.newestId;
    if (n.status) {
        subject.statusId = n.status->id;
        subject.author = n.status->account.acct;
        subject.visibility = n.status->visibilityRaw;
    }
    out.payload = subject.toPayload();
    return out;
}

platform::DesktopNotification DesktopNotifier::summary(
    const QList<models::Notification>& several, const QString& subtitle, bool showCounts)
{
    platform::DesktopNotification out;
    out.key = QStringLiteral("activities-summary");
    out.title = QCoreApplication::translate("DesktopNotifier", "%n new activities", nullptr,
                                            static_cast<int>(several.size()));
    QStringList lines;
    for (const models::Notification& n : several) {
        if (lines.size() == 2) {
            break;
        }
        lines.append(notificationSummary(n, showCounts));
    }
    out.body = lines.join(QStringLiteral(" · "));
    out.subtitle = subtitle;
    out.threadId = QStringLiteral("activities");
    out.target = QStringLiteral("activities");
    out.urgent = std::any_of(several.cbegin(), several.cend(), [](const auto& n) {
        return n.kind == models::NotificationKind::Mention;
    });
    out.actions = NotificationResponder::actionsFor(false, nullptr);
    NotificationSubject subject;
    for (const models::Notification& n : several) {
        if (models::isNewerId(n.newestId, subject.newestId)) {
            subject.newestId = n.newestId;
        }
    }
    out.payload = subject.toPayload();
    return out;
}

NotifierDecision DesktopNotifier::decide(const NotifierInput& in)
{
    NotifierDecision out;
    if (!in.markerKnown) {
        return out;
    }
    using When = NotificationDelivery::When;
    const bool digestDue = NotificationDelivery::digestDue(in.delivery, in.now);
    const bool bundleDue = NotificationDelivery::bundleDue(in.delivery, in.now);
    const auto wait = [&out](const models::Notification& n, const QDateTime& due) {
        ++out.held;
        out.waiting.append(n);
        if (due.isValid() && (!out.nextDue.isValid() || due < out.nextDue)) {
            out.nextDue = due;
        }
    };
    QList<models::Notification> fresh;
    QList<WaitingActivity> digest;
    QList<WaitingActivity> bundle;
    for (const models::Notification& n : in.page) {
        const auto raised = in.raised.constFind(n.id);
        if (raised != in.raised.cend() && *raised >= n.groupCount) {
            continue;
        }
        if (!models::isNewerId(n.newestId, in.readMarker)) {
            continue;   // read, here or elsewhere
        }
        const QDateTime created = n.createdAt.value_or(QDateTime());
        const bool backlog = created.isValid() && in.accountAddedAt.isValid()
                          && created < in.accountAddedAt;
        const bool stale = created.isValid() && in.now.isValid()
                        && created.secsTo(in.now) > (in.delivery.digest ? kStaleDigestHours : kStaleHours) * 3600;
        const bool switchedOff = !in.enabled || !in.kinds.contains(kindOf(n));
        const bool onScreen = in.activitiesOnScreen
                           || (n.status && !in.threadOnScreen.isEmpty()
                               && n.status->id == in.threadOnScreen);
        const bool filteredOut = n.status && notificationVerdict(in.filters, *n.status).hides();
        if (backlog || stale || switchedOff || onScreen || filteredOut) {
            out.settled.append(n);
            continue;
        }
        if (in.quiet || in.paused) {
            ++out.held;
            out.waiting.append(n);
            continue;
        }
        const int news = n.groupCount - in.raised.value(n.id, 0);
        switch (NotificationDelivery::whenFor(in.delivery, n)) {
        case When::Now:
            fresh.append(n);
            break;
        case When::Digest:
            if (digestDue) {
                digest.append({n, news});
            } else {
                wait(n, NotificationDelivery::nextDigest(in.delivery, in.now));
            }
            break;
        case When::Bundle:
            if (bundleDue) {
                bundle.append({n, news});
            } else {
                wait(n, in.delivery.lastBundle.addSecs(NotificationDelivery::kBundleSeconds));
            }
            break;
        }
    }
    const auto deliver = [&](const QList<WaitingActivity>& together, const QString& prefix) {
        if (together.size() == 1) {
            // One is said as itself; it is still no reason for a sound.
            auto single = present(together.first().notification, in.subtitle, in.filters,
                                  in.showCounts);
            single.urgent = false;
            out.post.append(single);
        } else if (!together.isEmpty()) {
            out.post.append(NotificationDelivery::summary(together, prefix, in.subtitle,
                                                          in.showCounts));
        }
        for (const WaitingActivity& w : together) {
            out.settled.append(w.notification);
        }
    };
    deliver(digest, QStringLiteral("digest"));
    deliver(bundle, QStringLiteral("bundle"));
    out.digestDelivered = in.delivery.digest && digestDue && !in.quiet && !in.paused;
    out.bundleDelivered = !bundle.isEmpty();
    if (fresh.isEmpty()) {
        return out;
    }
    if (fresh.size() > in.maxSeparate) {
        out.post.append(summary(fresh, in.subtitle, in.showCounts));
    } else {
        // Oldest first, so the newest is shown last and lands on top (and
        // is the one a single-balloon tray keeps).
        for (auto it = fresh.crbegin(); it != fresh.crend(); ++it) {
            out.post.append(present(*it, in.subtitle, in.filters, in.showCounts));
        }
    }
    out.settled.append(fresh);
    return out;
}

}  // namespace aloha::ui
