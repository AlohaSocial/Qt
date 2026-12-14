// SPDX-License-Identifier: MIT
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/TimelineModel.h"

#include "aloha/models/ContentClassifier.h"

#include <QLocale>
#include <QVariantMap>

namespace aloha::ui {

QString relativeTime(const QDateTime& when, const QDateTime& now)
{
    if (!when.isValid()) {
        return {};
    }
    const qint64 secs = when.secsTo(now);
    if (secs < 0) {
        return QObject::tr("now");
    }
    if (secs < 60) {
        return QObject::tr("%1s").arg(secs);
    }
    if (secs < 3600) {
        return QObject::tr("%1m").arg(secs / 60);
    }
    if (secs < 86400) {
        return QObject::tr("%1h").arg(secs / 3600);
    }
    if (secs < 86400 * 7) {
        return QObject::tr("%1d").arg(secs / 86400);
    }
    // Past a week the absolute date is more useful than "63d".
    return QLocale::system().toString(when.date(), QLocale::ShortFormat);
}

QString compactCount(int n)
{
    if (n <= 0) {
        return {};   // hidden when zero
    }
    if (n < 1000) {
        return QString::number(n);
    }
    if (n < 1000000) {
        const double k = n / 1000.0;
        return QObject::tr("%1K").arg(k, 0, 'f', k < 10 ? 1 : 0);
    }
    return QObject::tr("%1M").arg(n / 1000000.0, 0, 'f', 1);
}


TimelineModel::TimelineModel(QObject* parent) : QAbstractListModel(parent) {}

int TimelineModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> TimelineModel::roleNames() const
{
    return {
        {IdRole,                "statusId"},
        {AuthorNameRole,        "authorName"},
        {HandleRole,            "handle"},
        {AvatarUrlRole,         "avatarUrl"},
        {AvatarInitialsRole,    "avatarInitials"},
        {AvatarHueRole,         "avatarHue"},
        {TimeAgoRole,           "timeAgo"},
        {ContentStyledRole,     "contentStyled"},
        {ContentPlainRole,      "contentPlain"},
        {SpoilerTextRole,       "spoilerText"},
        {HasContentWarningRole, "hasContentWarning"},
        {BoostedByRole,         "boostedBy"},
        {InReplyToRole,         "inReplyTo"},
        {RepliesCountRole,      "repliesCount"},
        {ReblogsCountRole,      "reblogsCount"},
        {FavouritesCountRole,   "favouritesCount"},
        {FavouritedRole,        "favourited"},
        {RebloggedRole,         "reblogged"},
        {BookmarkedRole,        "bookmarked"},
        {AttachmentCountRole,   "attachmentCount"},
        {AttachmentAltRole,     "attachmentAlt"},
        {AttachmentUrlRole,     "attachmentUrl"},
        {AttachmentBlurHashRole,"attachmentBlurHash"},
        {AttachmentAspectRole,  "attachmentAspect"},
        {AttachmentIsVideoRole, "attachmentIsVideo"},
        {AttachmentsRole,       "attachments"},
        {ContentKindRole,       "contentKind"},
        {SensitiveRole,         "sensitive"},
        {IsGapMarkerRole,       "isGapMarker"},
        {AccountIdRole,         "accountId"},
        {StatusUrlRole,         "statusUrl"},
        {LanguageRole,          "language"},
        {PollRole,              "poll"},
        {TranslationAttributionRole, "translationAttribution"},
    };
}

const models::Status& TimelineModel::displayed(const Row& row) const
{
    return row.status.displayed();
}

QVariant TimelineModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size()) {
        return {};
    }
    const Row& row = rows_.at(index.row());
    const models::Status& s = displayed(row);

    switch (role) {
    case IdRole:             return s.id;
    case AuthorNameRole:     return s.account.bestName();
    case HandleRole:         return u'@' + s.account.acct;
    case AvatarUrlRole:      return s.account.avatar ? s.account.avatar->toString() : QString{};
    case AvatarInitialsRole: return row.initials;
    case AvatarHueRole:      return row.hue;
    case TimeAgoRole:
        return relativeTime(s.createdAt.value_or(QDateTime()),
                            QDateTime::currentDateTimeUtc());
    case ContentStyledRole:
        // 10 §4 — the translation replaces the body in place. The original
        // is still here, which is what makes the undo exact.
        return row.translatedStyled.isEmpty() ? row.rich.styled
                                              : row.translatedStyled;
    case ContentPlainRole:   return row.rich.plain;
    case TranslationAttributionRole: return row.translationAttribution;
    case AccountIdRole:      return s.account.id;
    case StatusUrlRole:      return s.url ? s.url->toString() : QString{};
    case LanguageRole:       return s.language;
    case PollRole: {
        if (!s.poll) {
            return {};
        }
        const models::Poll& poll = *s.poll;
        QVariantList options;
        for (qsizetype i = 0; i < poll.options.size(); ++i) {
            const models::PollOption& option = poll.options.at(i);
            // 05 §4 — a share is only drawn once the server has told us the
            // counts. Before a vote on a hidden-results poll it sends none,
            // and drawing 0% would be a claim nobody made.
            const bool hasCounts = option.votesCount.has_value();
            const int votes = option.votesCount.value_or(0);
            options.append(QVariantMap{
                {QStringLiteral("title"), option.title},
                {QStringLiteral("votes"), votes},
                {QStringLiteral("hasCounts"), hasCounts},
                {QStringLiteral("share"),
                 hasCounts && poll.votesCount > 0
                     ? static_cast<double>(votes) / poll.votesCount
                     : 0.0},
                {QStringLiteral("chosen"), poll.ownVotes.contains(static_cast<int>(i))},
            });
        }
        return QVariantMap{
            {QStringLiteral("id"), poll.id},
            {QStringLiteral("options"), options},
            {QStringLiteral("voted"), poll.voted},
            {QStringLiteral("expired"), poll.expired},
            {QStringLiteral("multiple"), poll.multiple},
            {QStringLiteral("votesCount"), poll.votesCount},
            {QStringLiteral("votersCount"), poll.votersCount.value_or(-1)},
            // Results are shown once the person has voted or the poll has
            // closed, which is Mastodon's own rule and the one readers expect.
            {QStringLiteral("showResults"), poll.voted || poll.expired},
        };
    }
    case SpoilerTextRole:    return s.spoilerText;
    case HasContentWarningRole: return s.hasContentWarning();
    case BoostedByRole:
        // 05 §4 — the context line carries boost attribution. One line,
        // never two.
        return row.status.isBoost() ? row.status.account.bestName() : QString{};
    case InReplyToRole:      return s.inReplyToId.has_value();
    case RepliesCountRole:   return compactCount(s.repliesCount);
    case ReblogsCountRole:   return compactCount(s.reblogsCount);
    case FavouritesCountRole:return compactCount(s.favouritesCount);
    case FavouritedRole:     return s.favourited;
    case RebloggedRole:      return s.reblogged;
    case BookmarkedRole:     return s.bookmarked;
    case AttachmentCountRole:return static_cast<int>(s.attachments.size());
    case AttachmentAltRole:
        return s.attachments.isEmpty() ? QString{} : s.attachments.front().description;
    case AttachmentUrlRole: {
        if (s.attachments.isEmpty()) {
            return QString{};
        }
        const models::MediaAttachment& a = s.attachments.front();
        // A video's still is its preview_url; only an image is fetched at
        // full size, and even then the scene graph is told a target size.
        if (a.kind == models::AttachmentKind::Image) {
            return a.url.toString();
        }
        return a.previewUrl ? a.previewUrl->toString() : QString{};
    }
    case AttachmentBlurHashRole:
        return s.attachments.isEmpty() ? QString{} : s.attachments.front().blurhash;
    case AttachmentAspectRole: {
        if (s.attachments.isEmpty()) {
            return 4.0 / 3.0;
        }
        // 05 §4 — aspect from meta.original, or the blurhash's own
        // dimensions, or a 4:3 default. Never guessed after the fact, because
        // a late guess is a layout shift.
        const auto aspect = s.attachments.front().original.effectiveAspect();
        return aspect.value_or(4.0 / 3.0);
    }
    case AttachmentsRole: {
        // 06 §8 — the viewer takes a list of attachments and a start index,
        // and knows nothing about which mode opened it.
        QVariantList out;
        out.reserve(s.attachments.size());
        for (const models::MediaAttachment& a : s.attachments) {
            QVariantMap item;
            item[QStringLiteral("url")] = a.url.toString();
            item[QStringLiteral("preview")] =
                a.previewUrl ? a.previewUrl->toString() : a.url.toString();
            item[QStringLiteral("blurHash")] = a.blurhash;
            item[QStringLiteral("aspect")] =
                a.original.effectiveAspect().value_or(4.0 / 3.0);
            // An ALT badge only where a description exists; never a fake one.
            item[QStringLiteral("description")] = a.description;
            item[QStringLiteral("isVideo")] =
                a.kind != models::AttachmentKind::Image && a.isVisual();
            item[QStringLiteral("kind")] = models::attachmentKindToString(a.kind);
            out.append(item);
        }
        return out;
    }
    case AttachmentIsVideoRole:
        return !s.attachments.isEmpty() && s.attachments.front().isVisual()
            && s.attachments.front().kind != models::AttachmentKind::Image;
    case ContentKindRole:
        return models::contentKindToString(
            models::ContentClassifier::classify(row.status).kind);
    case SensitiveRole:      return s.sensitive;
    case IsGapMarkerRole:    return false;
    default:                 return {};
    }
}

void TimelineModel::rebuild(Row& row) const
{
    const models::Status& s = row.status.displayed();
    row.rich     = html::Parser::parseStatus(s);
    row.initials = avatarInitials(s.account);
    row.hue      = avatarHue(s.account);
}

void TimelineModel::setStatuses(QList<models::Status> statuses)
{
    beginResetModel();
    rows_.clear();
    rows_.reserve(statuses.size());
    for (models::Status& s : statuses) {
        Row row;
        row.status = std::move(s);
        rebuild(row);
        rows_.push_back(std::move(row));
    }
    endResetModel();
    Q_EMIT countChanged();
}

int TimelineModel::indexOfStatus(const QString& statusId) const
{
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        // A boost is addressed by the status it shows, which is what every
        // action in the row already operates on — 06 §9 rule 1.
        if (rows_.at(i).status.displayed().id == statusId
            || rows_.at(i).status.id == statusId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

QString TimelineModel::accountIdAt(int row) const
{
    return row >= 0 && row < rows_.size()
               ? rows_.at(row).status.displayed().account.id
               : QString();
}

QVariantMap TimelineModel::linkTargetAt(int row, const QString& href) const
{
    if (row < 0 || row >= rows_.size()) {
        return {};
    }
    const html::LinkTarget* target = rows_.at(row).rich.resolve(href);
    if (target == nullptr) {
        // An href the parser did not produce: treat it as an ordinary URL
        // rather than dropping the click on the floor.
        return QVariantMap{{QStringLiteral("kind"), QStringLiteral("url")},
                           {QStringLiteral("url"), href}};
    }
    QString kind = QStringLiteral("url");
    if (target->kind == html::LinkKind::Mention) {
        kind = QStringLiteral("mention");
    } else if (target->kind == html::LinkKind::Hashtag) {
        kind = QStringLiteral("hashtag");
    }
    return QVariantMap{
        {QStringLiteral("kind"), kind},
        {QStringLiteral("url"), target->url.toString()},
        {QStringLiteral("accountId"), target->accountId},
        {QStringLiteral("acct"), target->acct},
        {QStringLiteral("tag"), target->tag},
    };
}

void TimelineModel::setTranslation(const QString& statusId, const QString& content,
                                   const QString& attribution)
{
    const int row = indexOfStatus(statusId);
    if (row < 0) {
        return;
    }
    // The translated body is HTML like the original, so it goes through the
    // same parser rather than being handed to Text as-is.
    rows_[row].translatedStyled = html::Parser::parse(content).styled;
    rows_[row].translationAttribution = attribution;
    const QModelIndex idx = index(row, 0);
    Q_EMIT dataChanged(idx, idx, {ContentStyledRole, TranslationAttributionRole});
}

void TimelineModel::clearTranslation(const QString& statusId)
{
    const int row = indexOfStatus(statusId);
    if (row < 0 || rows_.at(row).translatedStyled.isEmpty()) {
        return;
    }
    rows_[row].translatedStyled.clear();
    rows_[row].translationAttribution.clear();
    const QModelIndex idx = index(row, 0);
    Q_EMIT dataChanged(idx, idx, {ContentStyledRole, TranslationAttributionRole});
}

void TimelineModel::appendStatuses(const QList<models::Status>& statuses)
{
    if (statuses.isEmpty()) {
        return;
    }
    const int from = static_cast<int>(rows_.size());
    beginInsertRows({}, from, from + static_cast<int>(statuses.size()) - 1);
    for (const models::Status& s : statuses) {
        Row row;
        row.status = s;
        rebuild(row);
        rows_.push_back(std::move(row));
    }
    endInsertRows();
    Q_EMIT countChanged();
}

namespace {

/// A boost's action state lives on the boosted status, which is what every
/// mode shows — 06 §9 rule 1, one status, one truth.
models::Status& mutableDisplayed(models::Status& s)
{
    if (s.reblog) {
        // The shared payload is const by design; a local action replaces it
        // with an updated copy rather than mutating something other rows
        // may be holding.
        auto copy = std::make_shared<models::Status>(*s.reblog);
        models::Status& inner = *copy;
        s.reblog = copy;
        return inner;
    }
    return s;
}

}  // namespace

QString TimelineModel::statusIdAt(int row) const
{
    if (row < 0 || row >= rows_.size()) {
        return {};
    }
    return rows_.at(row).status.displayed().id;
}

QVariantList TimelineModel::attachmentsAt(int row) const
{
    if (row < 0 || row >= rows_.size()) {
        return {};
    }
    return data(index(row), AttachmentsRole).toList();
}

QString TimelineModel::authorNameAt(int row) const
{
    if (row < 0 || row >= rows_.size()) {
        return {};
    }
    return rows_.at(row).status.displayed().account.bestName();
}

bool TimelineModel::isFavouritedAt(int row) const
{
    return row >= 0 && row < rows_.size()
        && rows_.at(row).status.displayed().favourited;
}

bool TimelineModel::isRebloggedAt(int row) const
{
    return row >= 0 && row < rows_.size()
        && rows_.at(row).status.displayed().reblogged;
}

namespace {

bool& flagOf(models::Status& s, TimelineModel::Interaction which)
{
    switch (which) {
    case TimelineModel::Interaction::Favourite: return s.favourited;
    case TimelineModel::Interaction::Boost:     return s.reblogged;
    case TimelineModel::Interaction::Bookmark:  return s.bookmarked;
    }
    return s.bookmarked;
}

bool flagValue(const models::Status& s, TimelineModel::Interaction which)
{
    switch (which) {
    case TimelineModel::Interaction::Favourite: return s.favourited;
    case TimelineModel::Interaction::Boost:     return s.reblogged;
    case TimelineModel::Interaction::Bookmark:  return s.bookmarked;
    }
    return false;
}

int* countOf(models::Status& s, TimelineModel::Interaction which)
{
    switch (which) {
    case TimelineModel::Interaction::Favourite: return &s.favouritesCount;
    case TimelineModel::Interaction::Boost:     return &s.reblogsCount;
    case TimelineModel::Interaction::Bookmark:  return nullptr;
    }
    return nullptr;
}

QList<int> rolesOf(TimelineModel::Interaction which)
{
    switch (which) {
    case TimelineModel::Interaction::Favourite:
        return {TimelineModel::FavouritedRole, TimelineModel::FavouritesCountRole};
    case TimelineModel::Interaction::Boost:
        return {TimelineModel::RebloggedRole, TimelineModel::ReblogsCountRole};
    case TimelineModel::Interaction::Bookmark:
        return {TimelineModel::BookmarkedRole};
    }
    return {};
}

}  // namespace

bool TimelineModel::setInteraction(const QString& statusId, Interaction which, bool on)
{
    if (statusId.isEmpty()) {
        return false;
    }
    bool found = false;
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).status.displayed().id != statusId) {
            continue;
        }
        found = true;
        if (flagValue(rows_.at(i).status.displayed(), which) == on) {
            continue;
        }
        models::Status& s = mutableDisplayed(rows_[i].status);
        flagOf(s, which) = on;
        if (int* count = countOf(s, which)) {
            *count = std::max(0, *count + (on ? 1 : -1));
        }
        const QModelIndex idx = index(static_cast<int>(i));
        Q_EMIT dataChanged(idx, idx, rolesOf(which));
    }
    return found;
}

std::optional<bool> TimelineModel::interaction(const QString& statusId,
                                               Interaction which) const
{
    for (const Row& row : rows_) {
        if (row.status.displayed().id == statusId) {
            return flagValue(row.status.displayed(), which);
        }
    }
    return std::nullopt;
}

std::optional<models::Status> TimelineModel::statusById(const QString& statusId) const
{
    if (statusId.isEmpty()) {
        return std::nullopt;
    }
    for (const Row& row : rows_) {
        if (row.status.displayed().id == statusId) {
            return row.status.displayed();
        }
    }
    return std::nullopt;
}

std::optional<models::Status> TimelineModel::statusWithPoll(const QString& pollId) const
{
    if (pollId.isEmpty()) {
        return std::nullopt;
    }
    for (const Row& row : rows_) {
        const models::Status& s = row.status.displayed();
        if (s.poll && s.poll->id == pollId) {
            return s;
        }
    }
    return std::nullopt;
}

void TimelineModel::setPoll(const models::Poll& poll)
{
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        const models::Status& shown = rows_.at(i).status.displayed();
        if (!shown.poll || shown.poll->id != poll.id) {
            continue;
        }
        mutableDisplayed(rows_[i].status).poll = poll;
        const QModelIndex idx = index(static_cast<int>(i));
        Q_EMIT dataChanged(idx, idx, {PollRole});
    }
}

QVariantMap TimelineModel::linkTarget(const QString& statusId, const QString& href) const
{
    const int row = indexOfStatus(statusId);
    if (row < 0) {
        return QVariantMap{{QStringLiteral("kind"), QStringLiteral("url")},
                           {QStringLiteral("url"), href}};
    }
    return linkTargetAt(row, href);
}

void TimelineModel::toggleFavourite(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= rows_.size()) {
        return;
    }
    models::Status& s = mutableDisplayed(rows_[rowIndex].status);
    s.favourited = !s.favourited;
    s.favouritesCount = std::max(0, s.favouritesCount + (s.favourited ? 1 : -1));
    const QModelIndex i = index(rowIndex);
    Q_EMIT dataChanged(i, i, {FavouritedRole, FavouritesCountRole});
}

void TimelineModel::toggleReblog(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= rows_.size()) {
        return;
    }
    models::Status& s = mutableDisplayed(rows_[rowIndex].status);
    s.reblogged = !s.reblogged;
    s.reblogsCount = std::max(0, s.reblogsCount + (s.reblogged ? 1 : -1));
    const QModelIndex i = index(rowIndex);
    Q_EMIT dataChanged(i, i, {RebloggedRole, ReblogsCountRole});
}

void TimelineModel::toggleBookmark(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= rows_.size()) {
        return;
    }
    models::Status& s = mutableDisplayed(rows_[rowIndex].status);
    s.bookmarked = !s.bookmarked;
    const QModelIndex i = index(rowIndex);
    Q_EMIT dataChanged(i, i, {BookmarkedRole});
}

}  // namespace aloha::ui
