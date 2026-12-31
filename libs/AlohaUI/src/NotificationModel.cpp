// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/FilterEvaluator.h"
#include "aloha/ui/NotificationModel.h"

#include "aloha/ui/MinuteClock.h"

#include <QSet>

namespace aloha::ui {

QString relativeTime(const QDateTime&, const QDateTime&);   // TimelineModel.cpp

namespace {

/// G67 — Nextcloud Social's own kinds, which the shared enum does not name.
/// The web app's words.
QString summariseExtension(const QString& raw, const QString& subject)
{
    if (raw == QLatin1String("story:react")) {
        return QObject::tr("%1 reacted to your short").arg(subject);
    }
    if (raw == QLatin1String("story:comment")) {
        return QObject::tr("%1 replied to your short").arg(subject);
    }
    if (raw == QLatin1String("tagged")) {
        return QObject::tr("%1 tagged you in a photo").arg(subject);
    }
    if (raw == QLatin1String("bluesky:repost_liked")) {
        return QObject::tr("%1 favorited your boost").arg(subject);
    }
    if (raw == QLatin1String("bluesky:repost_reposted")) {
        return QObject::tr("%1 boosted your boost").arg(subject);
    }
    if (raw == QLatin1String("bluesky:verified")) {
        return QObject::tr("%1 verified your account on Bluesky").arg(subject);
    }
    if (raw == QLatin1String("bluesky:unverified")) {
        return QObject::tr("%1 no longer verifies your account on Bluesky").arg(subject);
    }
    if (raw == QLatin1String("bluesky:starterpack_joined")) {
        return QObject::tr("%1 joined Bluesky with your starter pack").arg(subject);
    }
    return {};
}

}  // namespace

/// 05 §7 — "Alice, Bob and 34 others favorited your post". The verb is the
/// notification's, and the subject collapses once a group is large.
QString notificationSummary(const models::Notification& n, bool showCounts)
{
    const QString who = n.sampleAccounts.isEmpty()
                            ? QObject::tr("Someone")
                            : n.sampleAccounts.front().bestName();
    const int others = n.groupCount - 1;

    QString subject = who;
    if (others == 1 && n.sampleAccounts.size() > 1) {
        subject = QObject::tr("%1 and %2").arg(who, n.sampleAccounts.at(1).bestName());
    } else if (others > 1) {
        subject = showCounts ? QObject::tr("%1 and %n others", nullptr, others).arg(who)
                             : QObject::tr("%1 and others").arg(who);
    }

    switch (n.kind) {
    case models::NotificationKind::Favourite:
        return QObject::tr("%1 favorited your post").arg(subject);
    case models::NotificationKind::Reblog:
        return QObject::tr("%1 boosted your post").arg(subject);
    case models::NotificationKind::Follow:
        return QObject::tr("%1 followed you").arg(subject);
    case models::NotificationKind::FollowRequest:
        return QObject::tr("%1 requested to follow you").arg(subject);
    case models::NotificationKind::Mention:
        // A direct message arrives as a mention of a direct post; the web
        // app names it for what it is.
        if (n.status && n.status->visibility == models::Visibility::Direct) {
            return QObject::tr("%1 sent you a private message").arg(subject);
        }
        return QObject::tr("%1 mentioned you").arg(subject);
    case models::NotificationKind::Poll:
        return QObject::tr("A poll you took part in has ended");
    case models::NotificationKind::Status:
        return QObject::tr("%1 posted").arg(subject);
    case models::NotificationKind::Update:
        return QObject::tr("%1 edited a post").arg(subject);
    case models::NotificationKind::ModerationWarning:
        return QObject::tr("You received a moderation warning");
    case models::NotificationKind::SeveredRelationships:
        return QObject::tr("Some of your follow relationships were severed");
    case models::NotificationKind::AdminSignUp:
        return QObject::tr("%1 signed up").arg(subject);
    case models::NotificationKind::AdminReport:
        return n.report && !n.report->targetName.isEmpty()
            ? QObject::tr("%1 reported %2").arg(subject, n.report->targetName)
            : QObject::tr("%1 filed a report").arg(subject);
    case models::NotificationKind::Unknown:
        break;
    }
    if (n.kindRaw == QLatin1String("annual_report")) {
        // As text, so the year is not grouped like a number ("2,026").
        return n.year > 0 ? QObject::tr("Your %1 in review is ready").arg(QString::number(n.year))
                          : QObject::tr("Your year in review is ready");
    }
    if (const QString extension = summariseExtension(n.kindRaw, subject);
        !extension.isEmpty()) {
        return extension;
    }
    // 04 §2 rule 3 — an unknown kind renders as a generic row rather than
    // disappearing.
    return QObject::tr("%1 did something").arg(subject);
}

namespace {

/// Mastodon's sentence for each moderation action.
QString warningSentence(const QString& action)
{
    if (action == QLatin1String("disable")) {
        return QObject::tr("Your account has been disabled.");
    }
    if (action == QLatin1String("mark_statuses_as_sensitive")) {
        return QObject::tr("Some of your posts have been marked as sensitive.");
    }
    if (action == QLatin1String("delete_statuses")) {
        return QObject::tr("Some of your posts have been removed.");
    }
    if (action == QLatin1String("sensitive")) {
        return QObject::tr("Your posts will be marked as sensitive from now on.");
    }
    if (action == QLatin1String("silence")) {
        return QObject::tr("Your account has been limited.");
    }
    if (action == QLatin1String("suspend")) {
        return QObject::tr("Your account has been suspended.");
    }
    return QObject::tr("Your account has received a moderation warning.");
}

/// What was cut off, by whom, and what it cost the reader.
QString severanceSentence(const models::SeveranceEvent& e)
{
    if (e.type == QLatin1String("account_suspension")) {
        return QObject::tr("A moderator suspended %1. You can no longer receive updates from them "
                           "or interact with them.").arg(e.targetName);
    }
    const QString sentence = e.type == QLatin1String("user_domain_block")
        ? QObject::tr("You blocked %1. Followers removed: %2. Follows removed: %3.")
        : QObject::tr("A moderator blocked %1. Followers removed: %2. Follows removed: %3.");
    return sentence.arg(e.targetName, QString::number(e.followersLost), QString::number(e.followingLost));
}

}  // namespace

QString notificationDetail(const models::Notification& n)
{
    if (n.warning) {
        return warningSentence(n.warning->action);
    }
    if (n.severance) {
        return severanceSentence(*n.severance);
    }
    return n.report ? n.report->comment.simplified() : QString();
}

QString notificationOpens(const models::Notification& n)
{
    using K = models::NotificationKind;
    // The account of a warning is the reader's own: never a profile.
    if (n.kind == K::ModerationWarning) {
        return QStringLiteral("warning");
    }
    if (n.kind == K::SeveredRelationships) {
        return QStringLiteral("severed");
    }
    if (n.kind == K::AdminReport) {
        return QStringLiteral("report");
    }
    if (n.kindRaw == QLatin1String("annual_report")) {
        return QStringLiteral("year");
    }
    // The web app's and Apple's rule: the post when there is one, else the
    // person (a follow, a request, a sign-up).
    if (n.status) {
        return QStringLiteral("status");
    }
    return n.primaryAccount() != nullptr ? QStringLiteral("profile") : QString{};
}

namespace {

QString glyphFor(models::NotificationKind kind)
{
    switch (kind) {
    case models::NotificationKind::Favourite:     return QStringLiteral("★");
    case models::NotificationKind::Reblog:        return QStringLiteral("↻");
    case models::NotificationKind::Follow:
    case models::NotificationKind::FollowRequest: return QStringLiteral("+");
    case models::NotificationKind::Mention:       return QStringLiteral("@");
    case models::NotificationKind::Poll:          return QStringLiteral("▤");
    case models::NotificationKind::ModerationWarning:
    case models::NotificationKind::SeveredRelationships:
    case models::NotificationKind::AdminReport:   return QStringLiteral("!");
    default:                                      return QStringLiteral("•");
    }
}

/// The tint names map to 05 §3's roles; boost green, favourite amber and
/// bookmark violet carry meaning and never move.
QString tintFor(models::NotificationKind kind)
{
    switch (kind) {
    case models::NotificationKind::Favourite: return QStringLiteral("favourite");
    case models::NotificationKind::Reblog:    return QStringLiteral("boost");
    case models::NotificationKind::Mention:   return QStringLiteral("accent");
    default:                                  return QStringLiteral("secondary");
    }
}

}  // namespace

NotificationModel::NotificationModel(QObject* parent) : QAbstractListModel(parent)
{
    connect(MinuteClock::instance(), &MinuteClock::minute, this, [this] {
        if (!rows_.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(rowCount() - 1), {TimeAgoRole});
        }
    });
}

int NotificationModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> NotificationModel::roleNames() const
{
    return {
        {IdRole, "notificationId"},
        {KindRole, "kind"},
        {SummaryRole, "summary"},
        {AuthorNameRole, "authorName"},
        {AvatarInitialsRole, "avatarInitials"},
        {AvatarHueRole, "avatarHue"},
        {AvatarUrlRole, "avatarUrl"},
        {TimeAgoRole, "timeAgo"},
        {GroupCountRole, "groupCount"},
        {StatusExcerptRole, "statusExcerpt"},
        {StatusIdRole, "statusId"},
        {GlyphRole, "glyph"},
        {TintRole, "tint"},
        {UnreadRole, "unread"},
        {CaughtUpAboveRole, "caughtUpAbove"},
        {AccountIdRole, "accountId"},
        {DayRole, "day"},
        {OpensRole, "opens"},
        {CanMuteRole, "canMute"},
        {MutedRole, "muted"},
        {GroupKeyRole, "groupKey"},
        {OthersRole, "others"},
        {AnswerRole, "answer"},
        {EventRole, "event"},
    };
}

QString NotificationModel::dayOf(const QDateTime& when, const QDateTime& now)
{
    if (!when.isValid()) {
        return QStringLiteral("earlier");
    }
    const QDate today = now.toLocalTime().date();
    const QDate day = when.toLocalTime().date();
    if (day >= today) {
        return QStringLiteral("today");
    }
    return day >= today.addDays(-6) ? QStringLiteral("week") : QStringLiteral("earlier");
}

QVariant NotificationModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    const models::Notification& n = row.notification;
    const models::Account* account = n.primaryAccount();

    switch (role) {
    case IdRole:      return n.id;
    case KindRole:
        return n.kind == models::NotificationKind::Unknown
            ? n.kindRaw : models::notificationKindToString(n.kind);
    case SummaryRole: return row.summary;
    case AuthorNameRole:
        return account != nullptr ? account->bestName() : QString{};
    case AvatarInitialsRole: return row.initials;
    case AvatarHueRole:      return row.hue;
    case AvatarUrlRole:
        return (account != nullptr && account->avatar) ? account->avatar->toString()
                                                       : QString{};
    case TimeAgoRole:
        return relativeTime(n.createdAt.value_or(QDateTime()),
                            QDateTime::currentDateTimeUtc());
    case GroupCountRole:     return n.groupCount;
    case StatusExcerptRole:  return row.excerpt;
    case StatusIdRole:       return n.status ? n.status->id : QString{};
    case GlyphRole:          return glyphFor(n.kind);
    case TintRole:           return tintFor(n.kind);
    case UnreadRole:
        return !readMarker_.isEmpty() && models::isNewerId(n.newestId, readMarker_);
    case CaughtUpAboveRole: {
        if (readMarker_.isEmpty() || index.row() == 0
            || models::isNewerId(n.newestId, readMarker_)) {
            return false;
        }
        const models::Notification& above = rows_.at(index.row() - 1).notification;
        return models::isNewerId(above.newestId, readMarker_);
    }
    case AccountIdRole:
        return account != nullptr ? account->id : QString{};
    case DayRole: {
        const QString day = dayOf(n.createdAt.value_or(QDateTime()),
                                  QDateTime::currentDateTime());
        return day == QLatin1String("today") ? QObject::tr("Today")
             : day == QLatin1String("week")  ? QObject::tr("This week")
                                             : QObject::tr("Earlier");
    }
    case OpensRole:
        return notificationOpens(n);
    case CanMuteRole:
        return n.status.has_value() && n.kind == models::NotificationKind::Mention;
    case MutedRole:
        return n.status.has_value() && n.status->muted;
    case GroupKeyRole:
        return n.isGroup && n.groupCount > 1 ? n.id : QString{};
    case OthersRole:
        return n.groupCount > 1 ? n.groupCount - 1 : 0;
    case AnswerRole:
        return account != nullptr ? answers_.value(account->id) : QString{};
    case EventRole:
        return QVariantMap{{QStringLiteral("sentence"), n.warning || n.severance ? notificationDetail(n)
                                : n.kind == models::NotificationKind::ModerationWarning ? warningSentence({})
                                                                                        : QString()},
                           {QStringLiteral("text"), n.warning ? n.warning->text : QString()},
                           {QStringLiteral("warningId"), n.warning ? n.warning->id : QString()},
                           {QStringLiteral("appeal"), n.warning ? n.warning->appealState : QString()},
                           {QStringLiteral("year"), n.year}};
    default:                 return {};
    }
}

QStringList NotificationModel::filterNames()
{
    return {QObject::tr("All"),       QObject::tr("Mentions"),
            QObject::tr("Favorites"), QObject::tr("Boosts"),
            QObject::tr("Follows"),   QObject::tr("Polls"),
            QObject::tr("Edits")};
}

QStringList NotificationModel::typesFor(const QString& filter)
{
    // Backed by types/exclude_types on the wire — 05 §7.
    static const QHash<QString, QStringList> map{
        {QStringLiteral("Mentions"),   {QStringLiteral("mention")}},
        {QStringLiteral("Boosts"),     {QStringLiteral("reblog")}},
        {QStringLiteral("Favourites"), {QStringLiteral("favourite")}},
        {QStringLiteral("Follows"),    {QStringLiteral("follow"),
                                        QStringLiteral("follow_request")}},
        {QStringLiteral("Polls"),      {QStringLiteral("poll")}},
        {QStringLiteral("Edits"),      {QStringLiteral("update")}},
    };
    return map.value(filter);
}

void NotificationModel::setFilter(const QString& value)
{
    if (filter_ == value) {
        return;
    }
    filter_ = value;
    Q_EMIT filterChanged();
    rebuild();
}

NotificationModel::Row NotificationModel::makeRow(const models::Notification& n) const
{
    Row row;
    row.notification = n;
    row.summary = notificationSummary(n, showCounts_);
    row.excerpt = n.status ? previewText(*n.status, notificationVerdict(filters_, *n.status)).left(160)
                           : notificationDetail(n);
    if (const models::Account* a = n.primaryAccount(); a != nullptr) {
        row.initials = avatarInitials(*a);
        row.hue = static_cast<int>(qHash(a->acct) % 360u);
    }
    return row;
}

bool NotificationModel::shows(const models::Notification& n) const
{
    if (n.status && notificationVerdict(filters_, *n.status).hides()) {
        return false;
    }
    const QStringList wanted = typesFor(filter_);
    return wanted.isEmpty() || wanted.contains(models::notificationKindToString(n.kind));
}

void NotificationModel::setNotifications(QList<models::Notification> notifications)
{
    source_ = std::move(notifications);
    if (source_.isEmpty()) {
        answers_.clear();   // another account
    }
    rebuild();
}

void NotificationModel::appendNotifications(const QList<models::Notification>& page)
{
    QSet<QString> held;
    for (const models::Notification& n : std::as_const(source_)) {
        held.insert(n.id);
    }
    QList<Row> added;
    for (const models::Notification& n : page) {
        if (held.contains(n.id)) {
            continue;
        }
        held.insert(n.id);
        source_.append(n);
        if (shows(n)) {
            added.append(makeRow(n));
        }
    }
    if (added.isEmpty()) {
        return;
    }
    const int first = static_cast<int>(rows_.size());
    beginInsertRows({}, first, first + static_cast<int>(added.size()) - 1);
    rows_.append(std::move(added));
    endInsertRows();
    Q_EMIT countChanged();
}

void NotificationModel::mergeNewest(const QList<models::Notification>& page)
{
    // Unchanged when the page is exactly the head already shown.
    bool same = page.size() <= source_.size();
    for (qsizetype i = 0; same && i < page.size(); ++i) {
        same = source_.at(i).id == page.at(i).id
            && source_.at(i).newestId == page.at(i).newestId
            && source_.at(i).groupCount == page.at(i).groupCount;
    }
    if (same) {
        return;
    }
    QSet<QString> fresh;
    for (const models::Notification& n : page) {
        fresh.insert(n.id);
    }
    QList<models::Notification> merged = page;
    for (const models::Notification& n : std::as_const(source_)) {
        if (!fresh.contains(n.id)) {
            merged.append(n);
        }
    }
    source_ = std::move(merged);
    refreshRows();
}

void NotificationModel::refreshRows()
{
    QList<Row> wanted;
    for (const models::Notification& n : std::as_const(source_)) {
        if (shows(n)) {
            wanted.append(makeRow(n));
        }
    }
    applyRows(std::move(wanted));
}

void NotificationModel::setFilters(const QList<models::FilterV2>& filters)
{
    filters_ = filters;
    refreshRows();
}

void NotificationModel::setShowCounts(bool show)
{
    if (show != showCounts_) {
        showCounts_ = show;
        refreshRows();
    }
}

void NotificationModel::setRequestAnswer(const QString& accountId, const QString& answer)
{
    if (answer.isEmpty()) {
        answers_.remove(accountId);
    } else {
        answers_.insert(accountId, answer);
    }
    for (int i = 0; i < rows_.size(); ++i) {
        const models::Account* who = rows_.at(i).notification.primaryAccount();
        if (who != nullptr && who->id == accountId) {
            Q_EMIT dataChanged(index(i), index(i), {AnswerRole});
        }
    }
}

void NotificationModel::applyRows(QList<Row> wanted)
{
    const int before = static_cast<int>(rows_.size());
    QSet<QString> keys;
    for (const Row& r : std::as_const(wanted)) {
        keys.insert(r.notification.id);
    }
    // Rows that left first, from the bottom so the indices stay true.
    for (int i = static_cast<int>(rows_.size()) - 1; i >= 0; --i) {
        if (!keys.contains(rows_.at(i).notification.id)) {
            beginRemoveRows({}, i, i);
            rows_.removeAt(i);
            endRemoveRows();
        }
    }
    const auto changed = [](const Row& a, const Row& b) {
        const models::Notification& x = a.notification;
        const models::Notification& y = b.notification;
        return x.newestId != y.newestId || x.groupCount != y.groupCount
            || a.summary != b.summary || a.excerpt != b.excerpt
            || x.sampleAccounts.size() != y.sampleAccounts.size()
            || (x.status.has_value() != y.status.has_value())
            || (x.status && y.status && x.status->muted != y.status->muted);
    };
    for (int j = 0; j < wanted.size(); ++j) {
        const QString& key = wanted.at(j).notification.id;
        if (j < rows_.size() && rows_.at(j).notification.id == key) {
            if (changed(rows_.at(j), wanted.at(j))) {
                rows_[j] = std::move(wanted[j]);
                Q_EMIT dataChanged(index(j), index(j));
            }
            continue;
        }
        int from = -1;
        for (int k = j + 1; k < rows_.size(); ++k) {
            if (rows_.at(k).notification.id == key) {
                from = k;
                break;
            }
        }
        if (from >= 0) {
            // A group that grew comes back to the top.
            beginMoveRows({}, from, from, {}, j);
            rows_.move(from, j);
            endMoveRows();
            rows_[j] = std::move(wanted[j]);
            Q_EMIT dataChanged(index(j), index(j));
        } else {
            beginInsertRows({}, j, j);
            rows_.insert(j, std::move(wanted[j]));
            endInsertRows();
        }
    }
    // The caught-up line belongs to whichever row now sits under the
    // newest read one.
    if (!rows_.isEmpty() && !readMarker_.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1),
                           {CaughtUpAboveRole, UnreadRole});
    }
    if (rows_.size() != before) {
        Q_EMIT countChanged();
    }
}

QString NotificationModel::newestId() const
{
    QString newest;
    for (const models::Notification& n : source_) {
        if (models::isNewerId(n.newestId, newest)) {
            newest = n.newestId;
        }
    }
    return newest;
}

QString NotificationModel::oldestId() const
{
    return source_.isEmpty() ? QString() : source_.back().oldestId;
}

void NotificationModel::setReadMarker(const QString& marker)
{
    if (readMarker_ == marker) {
        return;
    }
    readMarker_ = marker;
    if (!rows_.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1),
                           {UnreadRole, CaughtUpAboveRole});
    }
}

int NotificationModel::countNewerThan(const QString& marker) const
{
    return static_cast<int>(std::count_if(
        source_.cbegin(), source_.cend(),
        [&marker](const auto& n) { return models::isNewerId(n.newestId, marker); }));
}

std::optional<models::Status> NotificationModel::statusById(const QString& id) const
{
    if (id.isEmpty()) {
        return std::nullopt;
    }
    for (const models::Notification& n : source_) {
        if (n.status && n.status->id == id) {
            return n.status;
        }
    }
    return std::nullopt;
}

void NotificationModel::modifyStatus(const QString& id,
                                     const std::function<void(models::Status&)>& change)
{
    for (models::Notification& n : source_) {
        if (n.status && n.status->id == id) {
            change(*n.status);
        }
    }
    for (int i = 0; i < rows_.size(); ++i) {
        models::Notification& n = rows_[i].notification;
        if (n.status && n.status->id == id) {
            change(*n.status);
            Q_EMIT dataChanged(index(i), index(i));
        }
    }
}

void NotificationModel::rebuild()
{
    beginResetModel();
    rows_.clear();
    rows_.reserve(source_.size());
    for (const models::Notification& n : source_) {
        if (shows(n)) {
            rows_.push_back(makeRow(n));
        }
    }
    endResetModel();
    Q_EMIT countChanged();
}

void NotificationModel::setUnread(int value)
{
    if (unread_ == value) {
        return;
    }
    unread_ = value;
    Q_EMIT unreadChanged();
}

}  // namespace aloha::ui
