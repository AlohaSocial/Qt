// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AvatarIdentity.h"
#include "aloha/ui/MinuteClock.h"
#include "aloha/ui/TimelineModel.h"
#include "aloha/ui/FilterEvaluator.h"

#include "aloha/models/ContentClassifier.h"

#include <QJsonArray>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>

namespace aloha::ui {

QVariantList attachmentMaps(const QList<models::MediaAttachment>& attachments)
{
    // 06 §8 — the viewer takes a list of attachments and a start index,
    // and knows nothing about which mode opened it.
    QVariantList out;
    out.reserve(attachments.size());
    for (const models::MediaAttachment& a : attachments) {
        QVariantMap item;
        item[QStringLiteral("url")] = a.url.toString();
        item[QStringLiteral("preview")] = a.still().toString();
        item[QStringLiteral("previewSize")] = a.stillSize();
        item[QStringLiteral("blurHash")] = a.blurhash;
        item[QStringLiteral("aspect")] = a.original.effectiveAspect().value_or(4.0 / 3.0);
        // An ALT badge only where a description exists; never a fake one.
        item[QStringLiteral("description")] = a.description;
        item[QStringLiteral("isVideo")] = a.kind != models::AttachmentKind::Image && a.isVisual();
        item[QStringLiteral("kind")] = models::attachmentKindToString(a.kind);
        item[QStringLiteral("animated")] = a.isAnimated();
        out.append(item);
    }
    return out;
}

QString TimelineModel::interestReason(const QJsonObject& interest)
{
    QStringList named;
    const QJsonArray all = interest.value(u"tags").toArray();
    for (qsizetype i = 0; i < std::min<qsizetype>(3, all.size()); ++i) {
        named.append(QLatin1Char('#') + all.at(i).toString());
    }
    const QString tags = QLocale().createSeparatedList(named);
    const QString reason = interest.value(u"reason").toString();
    if (reason == QLatin1String("popular")) {
        return tr("Popular here");
    }
    if (reason == QLatin1String("followed")) {
        return tags.isEmpty() ? tr("Because you follow its hashtags") : tr("Because you follow %1").arg(tags);
    }
    if (reason == QLatin1String("interest")) {
        return tags.isEmpty() ? tr("Because of what you read") : tr("Because you read about %1").arg(tags);
    }
    if (reason == QLatin1String("related")) {
        return tags.isEmpty() ? tr("Close to what you read") : tr("Close to %1, which you read").arg(tags);
    }
    return tags.isEmpty() ? tr("Picked for you") : tr("Picked for you: %1").arg(tags);
}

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
    return QLocale().toString(when.date(), QLocale::ShortFormat);
}

QString absoluteTime(const QDateTime& when)
{
    if (!when.isValid()) {
        return {};
    }
    const QLocale locale;
    // The long date without its weekday, then the short time: "14 December
    // 2026, 13:05" rather than a format with seconds and a time zone.
    static const QRegularExpression weekday(QStringLiteral("d{4}[,.]?\\s*"));
    QString format = locale.dateFormat(QLocale::LongFormat);
    format.remove(weekday);
    const QDateTime local = when.toLocalTime();
    return QObject::tr("%1, %2").arg(locale.toString(local.date(), format.trimmed()),
                                     locale.toString(local.time(), QLocale::ShortFormat));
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


TimelineModel::TimelineModel(QObject* parent) : QAbstractListModel(parent)
{
    connect(MinuteClock::instance(), &MinuteClock::minute, this, &TimelineModel::refreshTimes);
}

void TimelineModel::refreshTimes()
{
    if (!rows_.isEmpty()) {
        // One signal for the whole list: a view reads the roles again for
        // the rows it has on screen and for no others.
        Q_EMIT dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1),
                           {TimeAgoRole, QuoteRole, EventRole});
    }
}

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
        {EventRole,             "event"},
        {SocialRole,            "social"},
        {PollRole,              "poll"},
        {TranslationAttributionRole, "translationAttribution"},
        {AuthorNameStyledRole,  "authorNameStyled"},
        {AuthorBotRole,         "authorBot"},
        {VisibilityRole,        "visibility"},
        {EditedRole,            "edited"},
        {EditedAtTextRole,      "editedAtText"},
        {CreatedAtTextRole,     "createdAtText"},
        {PinnedRole,            "pinned"},
        {MutedRole,             "muted"},
        {ContextKindRole,       "contextKind"},
        {ContextTextRole,       "contextText"},
        {CardRole,              "card"},
        {QuoteRole,             "quote"},
        {ApplicationRole,       "application"},
        {ApplicationUrlRole,    "applicationUrl"},
        {LinksRole,             "links"},
        {FavouritesNumberRole,  "favouritesNumber"},
        {ReblogsNumberRole,     "reblogsNumber"},
        {CaughtUpAboveRole,     "caughtUpAbove"},
        {FilterActionRole,      "filterAction"},
        {FilterTitleRole,       "filterTitle"},
        {VideoUrlRole,          "videoUrl"},
        {ReactionsRole,         "reactions"},
    };
}

namespace {

/// The address a link card or a link in the body is shown under: the host
/// without "www.".
QString displayHost(const QUrl& url)
{
    QString host = url.host();
    if (host.startsWith(QLatin1String("www."))) {
        host = host.mid(4);
    }
    return host;
}

/// "news.example/2026/a-long-headline…" — what a link is called in the
/// Links in This Post menu.
QString linkTitle(const QUrl& url)
{
    QString path = url.path();
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    QString title = displayHost(url) + path;
    constexpr int kMax = 48;
    if (title.size() > kMax) {
        title = title.left(kMax - 1) + QChar(0x2026);
    }
    return title;
}

/// The words the web app uses for a quote it cannot show.
QString quoteNotice(const QString& state)
{
    if (state == QLatin1String("pending")) {
        return QObject::tr("This quote is waiting for the quoted author to approve it.");
    }
    if (state == QLatin1String("rejected")) {
        return QObject::tr("The author of the quoted post did not allow this quote.");
    }
    if (state == QLatin1String("revoked")) {
        return QObject::tr("The author of the quoted post withdrew their permission "
                           "for this quote.");
    }
    return QObject::tr("The quoted post is not available.");
}

bool quoteStateBlocksFetch(const QString& state)
{
    return state == QLatin1String("pending") || state == QLatin1String("rejected")
        || state == QLatin1String("revoked") || state == QLatin1String("deleted")
        || state == QLatin1String("unauthorized");
}

}  // namespace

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

    if (!row.gapId.isEmpty()) {
        // A gap row has no post: its id is the marker's, and every other
        // role reads as empty.
        if (role == IsGapMarkerRole) {
            return true;
        }
        if (role == IdRole) {
            return row.gapId;
        }
    }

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
    case SocialRole:         return s.social.toVariantMap();
    case EventRole: {
        // G44 — the card's facts, dates already in the reader's words.
        if (!s.event) {
            return QVariantMap{};
        }
        const models::StatusEvent& e = *s.event;
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QDateTime start = e.start->toLocalTime();
        const QLocale locale;
        const auto day = [&locale](const QDateTime& t) {
            return locale.toString(t.date(), QLocale::LongFormat) + QStringLiteral(", ")
                 + locale.toString(t.time(), QLocale::ShortFormat);
        };
        QString when = day(start);
        if (e.end) {
            const QDateTime end = e.end->toLocalTime();
            when += QStringLiteral(" – ")
                  + (end.date() == start.date() ? locale.toString(end.time(), QLocale::ShortFormat) : day(end));
        }
        return QVariantMap{
            {QStringLiteral("name"), e.name},
            {QStringLiteral("when"), when},
            {QStringLiteral("location"), e.location},
            {QStringLiteral("status"), e.status},
            {QStringLiteral("participationUrl"), e.participationUrl ? e.participationUrl->toString() : QString()},
            {QStringLiteral("happeningNow"), *e.start <= now && (e.end ? now < *e.end : now < e.start->addSecs(3 * 3600))},
            {QStringLiteral("over"), e.end ? *e.end < now : e.start->addSecs(3 * 3600) < now},
        };
    }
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
            // The web app's "· Ends {date}"; empty once closed or undated.
            {QStringLiteral("endsText"),
             !poll.expired && poll.expiresAt
                 ? tr("Ends %1").arg(absoluteTime(*poll.expiresAt))
                 : QString()},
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
        // A video's still is its preview; of an image, the picture itself.
        // A list draws the smaller one where that is enough: AttachmentsRole.
        if (a.kind == models::AttachmentKind::Image) {
            return a.url.isEmpty() ? a.still().toString() : a.url.toString();
        }
        return a.still().toString();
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
    case AttachmentsRole:
        return attachmentMaps(s.attachments);
    case AttachmentIsVideoRole:
        return !s.attachments.isEmpty() && s.attachments.front().isVisual()
            && s.attachments.front().kind != models::AttachmentKind::Image;
    case ContentKindRole:
        return models::contentKindToString(
            models::ContentClassifier::classify(row.status).kind);
    case SensitiveRole:      return s.sensitive;
    case IsGapMarkerRole:    return false;
    case CaughtUpAboveRole:
        return index.row() > 0 && !caughtUpId_.isEmpty() && row.status.id == caughtUpId_;
    case FilterActionRole:   return row.filterAction;
    case ReactionsRole: {
        QVariantList list;
        for (const models::Reaction& r : s.reactions) {
            list.append(QVariantMap{{QStringLiteral("name"), r.name},
                                    {QStringLiteral("count"), r.count},
                                    {QStringLiteral("me"), r.me},
                                    {QStringLiteral("url"), r.url ? r.url->toString() : QString()}});
        }
        return list;
    }
    case VideoUrlRole:
        return s.attachments.isEmpty() || s.attachments.front().kind == models::AttachmentKind::Image
                   ? QString() : s.attachments.front().url.toString();
    case FilterTitleRole:    return row.filterTitle;
    case AuthorNameStyledRole: return row.authorStyled;
    case AuthorBotRole:      return s.account.bot;
    case VisibilityRole:     return s.visibilityRaw;
    case EditedRole:         return s.editedAt.has_value();
    case EditedAtTextRole:
        return s.editedAt ? tr("Edited %1").arg(absoluteTime(*s.editedAt)) : QString();
    case CreatedAtTextRole:  return absoluteTime(s.createdAt.value_or(QDateTime()));
    case PinnedRole:         return s.pinned;
    case MutedRole:          return s.muted;
    case ContextKindRole:
    case ContextTextRole: {
        // 05 §4 — one context line, never two: a boost says who boosted, a
        // pinned post says so, and a reply says whom it answers.
        QString kind;
        QString text;
        if (row.status.isBoost()) {
            kind = QStringLiteral("boost");
            text = tr("Boosted by %1").arg(row.status.account.bestName());
        } else if (s.pinned) {
            kind = QStringLiteral("pinned");
            text = tr("Pinned");
        } else if (const QJsonObject why = s.social.value(u"interest").toObject(); !why.isEmpty()) {
            kind = QStringLiteral("interest");
            text = interestReason(why);
        } else if (s.inReplyToAccountId || s.inReplyToId) {
            kind = QStringLiteral("reply");
            const QString to = s.inReplyToAccountId.value_or(QString());
            if (!to.isEmpty() && to == s.account.id) {
                // A self-reply omits the self-mention; it continues a thread.
                text = tr("Continued thread");
            } else {
                text = tr("Replying");
                for (const models::Mention& m : s.mentions) {
                    if (!to.isEmpty() && m.id == to) {
                        text = tr("Replying to @%1").arg(m.acct);
                        break;
                    }
                }
            }
        }
        return role == ContextKindRole ? kind : text;
    }
    case CardRole: {
        // A card stands in for media the post does not have; next to a
        // photograph it is one picture too many.
        if (!s.card || !s.attachments.isEmpty() || !s.card->url.isValid()
            || s.card->title.trimmed().isEmpty()) {
            return {};
        }
        const models::Card& card = *s.card;
        const double aspect = card.width > 0 && card.height > 0
                                  ? static_cast<double>(card.width) / card.height
                                  : 1.91;
        return QVariantMap{
            {QStringLiteral("url"), card.url.toString()},
            {QStringLiteral("title"), card.title.trimmed()},
            {QStringLiteral("description"), card.description.trimmed()},
            {QStringLiteral("host"), card.providerName.isEmpty() ? displayHost(card.url)
                                                                 : card.providerName},
            {QStringLiteral("image"), card.image ? card.image->toString() : QString()},
            {QStringLiteral("blurHash"), card.blurhash},
            {QStringLiteral("aspect"), std::clamp(aspect, 1.0, 2.4)},
        };
    }
    case QuoteRole: {
        const models::Status* quoted =
            s.quote ? s.quote.get() : row.fetchedQuote.get();
        if (quoted != nullptr) {
            QString mediaUrl;
            QString mediaPreview;
            QSize mediaPreviewSize;
            QString mediaBlurHash;
            for (const models::MediaAttachment& a : quoted->attachments) {
                if (!a.isVisual()) {
                    continue;
                }
                mediaPreview = a.still().toString();
                mediaPreviewSize = a.stillSize();
                mediaUrl = a.kind == models::AttachmentKind::Image && !a.url.isEmpty()
                               ? a.url.toString() : mediaPreview;
                mediaBlurHash = a.blurhash;
                break;
            }
            return QVariantMap{
                {QStringLiteral("state"), QStringLiteral("shown")},
                {QStringLiteral("statusId"), quoted->id},
                {QStringLiteral("authorName"), quoted->account.bestName()},
                {QStringLiteral("accountId"), quoted->account.id},
                {QStringLiteral("handle"), u'@' + quoted->account.acct},
                {QStringLiteral("avatarUrl"),
                 quoted->account.avatar ? quoted->account.avatar->toString() : QString()},
                {QStringLiteral("avatarInitials"), avatarInitials(quoted->account)},
                {QStringLiteral("avatarHue"), avatarHue(quoted->account)},
                {QStringLiteral("timeAgo"),
                 relativeTime(quoted->createdAt.value_or(QDateTime()),
                              QDateTime::currentDateTimeUtc())},
                {QStringLiteral("contentStyled"), row.quoteRich.styled},
                {QStringLiteral("spoilerText"), quoted->spoilerText},
                {QStringLiteral("hasContentWarning"), quoted->hasContentWarning()},
                {QStringLiteral("mediaUrl"), mediaUrl},
                {QStringLiteral("mediaPreview"), mediaPreview},
                {QStringLiteral("mediaPreviewSize"), mediaPreviewSize},
                {QStringLiteral("mediaBlurHash"), mediaBlurHash},
                {QStringLiteral("sensitive"), quoted->sensitive},
                {QStringLiteral("notice"), QString()},
            };
        }
        const bool hasId = s.quoteOfId.has_value() && !s.quoteOfId->isEmpty();
        if (!hasId && s.quoteState.isEmpty()) {
            return {};
        }
        if (s.quoteState == QLatin1String("accepted") && !hasId) {
            return {};
        }
        if (hasId && !row.quoteFailed && !quoteStateBlocksFetch(s.quoteState)) {
            return QVariantMap{{QStringLiteral("state"), QStringLiteral("loading")},
                               {QStringLiteral("statusId"), *s.quoteOfId},
                               {QStringLiteral("notice"), QString()}};
        }
        return QVariantMap{{QStringLiteral("state"), QStringLiteral("notice")},
                           {QStringLiteral("statusId"), s.quoteOfId.value_or(QString())},
                           {QStringLiteral("notice"), quoteNotice(s.quoteState)}};
    }
    case FavouritesNumberRole: return s.favouritesCount;
    case ReblogsNumberRole:  return s.reblogsCount;
    case ApplicationRole:
        return s.application ? tr("via %1").arg(s.application->name) : QString();
    case ApplicationUrlRole:
        return s.application && s.application->website
                   ? s.application->website->toString()
                   : QString();
    case LinksRole: {
        QVariantList out;
        QSet<QString> seen;
        for (const html::LinkTarget& link : row.rich.links) {
            if (link.kind != html::LinkKind::Url || !link.url.isValid()) {
                continue;
            }
            const QString scheme = link.url.scheme();
            if (scheme != QLatin1String("https") && scheme != QLatin1String("http")) {
                continue;
            }
            const QString address = link.url.toString();
            if (seen.contains(address)) {
                continue;
            }
            seen.insert(address);
            out.append(QVariantMap{{QStringLiteral("url"), address},
                                   {QStringLiteral("title"), linkTitle(link.url)}});
        }
        return out;
    }
    default:                 return {};
    }
}

QList<models::Status> TimelineModel::statuses() const
{
    QList<models::Status> out;
    for (const Row& row : rows_) {
        if (!row.status.id.isEmpty()) {
            out.append(row.status);
        }
    }
    return out;
}

void TimelineModel::setFilters(const QList<models::FilterV2>& filters)
{
    filters_ = filters;
    for (int i = 0; i < rows_.size(); ++i) {
        const QString before = rows_.at(i).filterAction;
        applyFilters(rows_[i]);
        if (rows_.at(i).filterAction != before) {
            const QModelIndex at = index(i);
            Q_EMIT dataChanged(at, at, {FilterActionRole, FilterTitleRole});
        }
    }
}

void TimelineModel::setFilterContext(models::FilterContext context)
{
    filterContext_ = context;
    setFilters(filters_);
}

void TimelineModel::applyFilters(Row& row) const
{
    const FilterVerdict verdict = filterVerdict(filters_, filterContext_, row.status);
    row.filterAction = verdict.action;
    row.filterTitle = verdict.title;
}

void TimelineModel::rebuild(Row& row) const
{
    applyFilters(row);
    const models::Status& s = row.status.displayed();
    row.rich     = html::Parser::parseStatus(s);
    row.initials = avatarInitials(s.account);
    row.hue      = avatarHue(s.account);
    // The display name goes through the parser as text, so a name carrying
    // :custom_emoji: shows the picture and a name carrying markup does not.
    html::Parser::Context nameContext;
    nameContext.emojis = s.account.emojis;
    row.authorStyled = html::Parser::parse(s.account.bestName().toHtmlEscaped(),
                                           nameContext).styled;
    const models::Status* quoted = s.quote ? s.quote.get() : row.fetchedQuote.get();
    row.quoteRich = quoted != nullptr ? html::Parser::parseStatus(*quoted)
                                      : html::RichText{};
}

TimelineModel::Row TimelineModel::makeRow(const models::Status& status) const
{
    Row row;
    row.status = status;
    rebuild(row);
    return row;
}

void TimelineModel::insertStatuses(int position, const QList<models::Status>& statuses)
{
    if (statuses.isEmpty()) {
        return;
    }
    position = std::clamp(position, 0, static_cast<int>(rows_.size()));
    beginInsertRows({}, position, position + static_cast<int>(statuses.size()) - 1);
    for (qsizetype i = 0; i < statuses.size(); ++i) {
        rows_.insert(position + i, makeRow(statuses.at(i)));
    }
    endInsertRows();
    Q_EMIT countChanged();
}

void TimelineModel::removeRowAt(int row)
{
    if (row < 0 || row >= rows_.size()) {
        return;
    }
    beginRemoveRows({}, row, row);
    aboutToRemoveRow(row);
    rows_.removeAt(row);
    endRemoveRows();
}

void TimelineModel::setStatuses(QList<models::Status> statuses)
{
    beginResetModel();
    filteredOut_.clear();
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

namespace {

bool samePoll(const std::optional<models::Poll>& a, const std::optional<models::Poll>& b)
{
    if (a.has_value() != b.has_value()) {
        return false;
    }
    if (!a) {
        return true;
    }
    if (a->votesCount != b->votesCount || a->expired != b->expired || a->voted != b->voted
        || a->votersCount != b->votersCount || a->ownVotes != b->ownVotes
        || a->options.size() != b->options.size()) {
        return false;
    }
    for (qsizetype i = 0; i < a->options.size(); ++i) {
        if (a->options.at(i).votesCount != b->options.at(i).votesCount) {
            return false;
        }
    }
    return true;
}

bool sameReactions(const QList<models::Reaction>& a, const QList<models::Reaction>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](const models::Reaction& x, const models::Reaction& y) {
                          return x.name == y.name && x.count == y.count && x.me == y.me;
                      });
}

bool sameAttachments(const QList<models::MediaAttachment>& a,
                     const QList<models::MediaAttachment>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](const models::MediaAttachment& x, const models::MediaAttachment& y) {
                          return x.url == y.url && x.previewUrl == y.previewUrl
                              && x.description == y.description;
                      });
}

bool sameEvent(const std::optional<models::StatusEvent>& a,
               const std::optional<models::StatusEvent>& b)
{
    return a.has_value() == b.has_value() && (!a || a->toJson() == b->toJson());
}

/// Whether a refreshed copy of a post would draw any differently. A row
/// that would not is left alone rather than redrawn on every refresh.
bool sameForDisplay(const models::Status& a, const models::Status& b)
{
    if (static_cast<bool>(a.reblog) != static_cast<bool>(b.reblog)) {
        return false;
    }
    if (a.reblog && !sameForDisplay(*a.reblog, *b.reblog)) {
        return false;
    }
    return a.content == b.content && a.spoilerText == b.spoilerText
        && a.sensitive == b.sensitive && a.editedAt == b.editedAt
        && a.repliesCount == b.repliesCount && a.reblogsCount == b.reblogsCount
        && a.favouritesCount == b.favouritesCount && a.favourited == b.favourited
        && a.reblogged == b.reblogged && a.bookmarked == b.bookmarked
        && a.pinned == b.pinned && a.muted == b.muted
        && a.account.displayName == b.account.displayName
        && a.account.avatar == b.account.avatar
        && a.visibilityRaw == b.visibilityRaw && a.language == b.language
        && sameAttachments(a.attachments, b.attachments)
        && sameReactions(a.reactions, b.reactions) && sameEvent(a.event, b.event)
        && a.application.has_value() == b.application.has_value()
        && a.card.has_value() == b.card.has_value()
        && (!a.card || a.card->url == b.card->url)
        && (!a.card || a.card->title == b.card->title)
        && a.quoteOfId == b.quoteOfId && a.quoteState == b.quoteState
        && static_cast<bool>(a.quote) == static_cast<bool>(b.quote)
        && samePoll(a.poll, b.poll);
}

}  // namespace

bool TimelineModel::passes(const FeedFilter& filter, const models::Status& s)
{
    if (!filter.showBoosts && s.reblog) {
        return false;
    }
    // A boosted reply was chosen by the person boosting it; only the
    // timeline's own replies are left out.
    if (!filter.showReplies && !s.reblog && s.inReplyToId && !s.inReplyToId->isEmpty()) {
        const QString to = s.inReplyToAccountId.value_or(QString());
        const bool thread = !to.isEmpty() && to == s.account.id;
        const bool toReader = !to.isEmpty() && !filter.readerAccountId.isEmpty()
                           && to == filter.readerAccountId;
        if (!thread && !toReader) {
            return false;
        }
    }
    return true;
}

QString TimelineModel::keyOf(const Row& row)
{
    return row.gapId.isEmpty() ? row.status.id : row.gapId;
}

void TimelineModel::setFeedFilter(const FeedFilter& filter)
{
    if (!(filter_ == filter)) {
        filter_ = filter;
        filteredOut_.clear();
    }
}

QSet<QString> TimelineModel::knownEntries(const QSet<QString>& changed) const
{
    QSet<QString> known;
    known.reserve(rows_.size() + filteredOut_.size());
    for (const QString& id : filteredOut_) {
        if (!changed.contains(id)) {
            known.insert(id);
        }
    }
    for (const Row& row : rows_) {
        const models::Status& shown = row.status.displayed();
        if (row.gapId.isEmpty() && !changed.contains(row.status.id)
            && !changed.contains(shown.id)
            && !(shown.quoteOfId && changed.contains(*shown.quoteOfId))) {
            known.insert(row.status.id);
        }
    }
    return known;
}

void TimelineModel::updateRow(qsizetype at, const models::Status& fresh)
{
    Row& row = rows_[at];
    if (!row.gapId.isEmpty() || sameForDisplay(row.status, fresh)) {
        return;
    }
    const bool sameBody = row.status.displayed().content == fresh.displayed().content;
    const bool sameQuote = row.status.displayed().quoteOfId == fresh.displayed().quoteOfId;
    row.status = fresh;
    if (!sameBody) {
        row.translatedStyled.clear();
        row.translationAttribution.clear();
    }
    if (!sameQuote) {
        row.fetchedQuote.reset();
        row.quoteFailed = false;
    }
    rebuild(row);
    const QModelIndex changed = index(static_cast<int>(at));
    Q_EMIT dataChanged(changed, changed);
}

void TimelineModel::setEntries(const QList<Entry>& incoming)
{
    const auto keyOfEntry = [](const Entry* e) {
        return !e->keep.isEmpty() ? e->keep : e->gapId.isEmpty() ? e->status.id : e->gapId;
    };
    // The filter first, and a gap that would now sit first or next to
    // another gap is dropped with what it stood between.
    QList<const Entry*> wanted;
    wanted.reserve(incoming.size());
    for (const Entry& e : incoming) {
        const bool gap = !e.gapId.isEmpty();
        if (!e.keep.isEmpty() ? filteredOut_.contains(e.keep)
                              : !gap && !passes(filter_, e.status)) {
            filteredOut_.insert(keyOfEntry(&e));
            continue;
        }
        if (gap && (wanted.isEmpty() || !wanted.back()->gapId.isEmpty())) {
            continue;
        }
        if (e.keep.isEmpty() && !gap && !filteredOut_.isEmpty()) {
            filteredOut_.remove(e.status.id);
        }
        wanted.append(&e);
    }
    while (!wanted.isEmpty() && !wanted.back()->gapId.isEmpty()) {
        wanted.removeLast();
    }

    // A refresh leaves nearly everything where it is. The rows that are the
    // same at the top and at the bottom are set aside, and only what is
    // between them is looked at closely.
    const qsizetype shorter = std::min(rows_.size(), wanted.size());
    qsizetype head = 0;
    while (head < shorter && keyOf(rows_.at(head)) == keyOfEntry(wanted.at(head))) {
        ++head;
    }
    qsizetype tail = 0;
    while (tail < shorter - head
           && keyOf(rows_.at(rows_.size() - 1 - tail))
                  == keyOfEntry(wanted.at(wanted.size() - 1 - tail))) {
        ++tail;
    }
    const qsizetype oldEnd = rows_.size() - tail;
    const qsizetype newEnd = wanted.size() - tail;
    const int countBefore = static_cast<int>(rows_.size());

    const auto newRow = [this](const Entry* e) {
        Row row;
        row.gapId = e->gapId;
        row.status = e->status;
        if (row.gapId.isEmpty()) {
            rebuild(row);
        }
        return row;
    };
    const auto update = [this, &wanted](qsizetype row, qsizetype entry) {
        if (wanted.at(entry)->keep.isEmpty()) {
            updateRow(row, wanted.at(entry)->status);
        }
    };

    QSet<QString> newKeys;
    for (qsizetype j = head; j < newEnd; ++j) {
        newKeys.insert(keyOfEntry(wanted.at(j)));
    }
    QHash<QString, qsizetype> oldKeys;
    for (qsizetype i = head; i < oldEnd; ++i) {
        oldKeys.insert(keyOf(rows_.at(i)), i);
    }

    // Rows that stay must keep their order; if they do not (the ranked feed
    // read anew), start over.
    bool inOrder = newKeys.size() == newEnd - head;
    qsizetype last = -1;
    for (qsizetype j = head; j < newEnd && inOrder; ++j) {
        if (const auto it = oldKeys.constFind(keyOfEntry(wanted.at(j))); it != oldKeys.cend()) {
            inOrder = *it > last;
            last = *it;
        }
    }
    if (!inOrder) {
        beginResetModel();
        QHash<QString, Row> old;
        for (Row& row : rows_) {
            const QString key = keyOf(row);
            old.insert(key, std::move(row));
        }
        rows_.clear();
        for (const Entry* e : std::as_const(wanted)) {
            if (e->keep.isEmpty()) {
                rows_.append(newRow(e));
            } else if (const auto it = old.constFind(e->keep); it != old.cend()) {
                rows_.append(*it);
            }
        }
        endResetModel();
        Q_EMIT countChanged();
        return;
    }

    for (qsizetype i = 0; i < head; ++i) {
        update(i, i);
    }
    qsizetype i = head;
    qsizetype j = head;
    while (j < newEnd) {
        const QString key = keyOfEntry(wanted.at(j));
        if (i < rows_.size() - tail && keyOf(rows_.at(i)) == key) {
            update(i, j);
            ++i;
            ++j;
            continue;
        }
        if (i < rows_.size() - tail && !newKeys.contains(keyOf(rows_.at(i)))) {
            removeRowAt(static_cast<int>(i));
            continue;
        }
        // A run of new rows goes in at once.
        qsizetype run = j;
        while (run < newEnd && !oldKeys.contains(keyOfEntry(wanted.at(run)))) {
            ++run;
        }
        beginInsertRows({}, static_cast<int>(i), static_cast<int>(i + (run - j)) - 1);
        rows_.insert(i, run - j, Row{});
        for (qsizetype k = j; k < run; ++k) {
            rows_[i + (k - j)] = newRow(wanted.at(k));
        }
        endInsertRows();
        i += run - j;
        j = run;
    }
    while (i < rows_.size() - tail) {
        removeRowAt(static_cast<int>(rows_.size() - tail) - 1);
    }
    for (qsizetype t = 0; t < tail; ++t) {
        update(rows_.size() - 1 - t, wanted.size() - 1 - t);
    }
    // The caught-up line belongs above its row only while something is
    // above it, which an insertion at the top changes.
    if (const int row = caughtUpRow(); row >= 0) {
        const QModelIndex at = index(row);
        Q_EMIT dataChanged(at, at, {CaughtUpAboveRole});
    }
    if (rows_.size() != countBefore) {
        Q_EMIT countChanged();
    }
}

int TimelineModel::caughtUpRow() const
{
    if (caughtUpId_.isEmpty()) {
        return -1;
    }
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).gapId.isEmpty() && rows_.at(i).status.id == caughtUpId_) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void TimelineModel::setCaughtUpId(const QString& id)
{
    if (caughtUpId_ == id) {
        return;
    }
    const int before = caughtUpRow();
    caughtUpId_ = id;
    const int after = caughtUpRow();
    for (const int row : {before, after}) {
        if (row >= 0) {
            const QModelIndex at = index(row);
            Q_EMIT dataChanged(at, at, {CaughtUpAboveRole});
        }
    }
}

QString TimelineModel::gapIdAt(int row) const
{
    return row >= 0 && row < rows_.size() ? rows_.at(row).gapId : QString();
}

QString TimelineModel::entryIdFrom(int row) const
{
    for (qsizetype i = std::max(0, row); i < rows_.size(); ++i) {
        if (rows_.at(i).gapId.isEmpty()) {
            return rows_.at(i).status.id;
        }
    }
    return {};
}

QStringList TimelineModel::entryIds() const
{
    QStringList out;
    out.reserve(rows_.size());
    for (const Row& r : rows_) {
        out.append(keyOf(r));
    }
    return out;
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
        return {TimelineModel::FavouritedRole, TimelineModel::FavouritesCountRole,
                TimelineModel::FavouritesNumberRole};
    case TimelineModel::Interaction::Boost:
        return {TimelineModel::RebloggedRole, TimelineModel::ReblogsCountRole,
                TimelineModel::ReblogsNumberRole};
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

bool TimelineModel::modifyStatus(const QString& statusId,
                                 const std::function<void(models::Status&)>& change)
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
        change(mutableDisplayed(rows_[i].status));
        rebuild(rows_[i]);
        const QModelIndex idx = index(static_cast<int>(i));
        Q_EMIT dataChanged(idx, idx);
    }
    return found;
}

bool TimelineModel::replaceStatus(const models::Status& fresh)
{
    const models::Status& shown = fresh.displayed();
    return modifyStatus(shown.id, [&shown](models::Status& s) {
        const bool sameQuote = s.quoteOfId == shown.quoteOfId;
        auto keptQuote = s.quote;
        s = shown;
        if (!s.quote && sameQuote) {
            s.quote = keptQuote;
        }
    });
}

std::optional<models::Status> TimelineModel::statusAt(int row) const
{
    if (row < 0 || row >= rows_.size() || !rows_.at(row).gapId.isEmpty()) {
        return std::nullopt;
    }
    return rows_.at(row).status;
}

int TimelineModel::removeStatus(const QString& statusId)
{
    if (statusId.isEmpty()) {
        return 0;
    }
    int removed = 0;
    for (qsizetype i = rows_.size() - 1; i >= 0; --i) {
        const models::Status& s = rows_.at(i).status;
        if (s.id == statusId || s.displayed().id == statusId) {
            removeRowAt(static_cast<int>(i));
            ++removed;
        }
    }
    if (removed > 0) {
        Q_EMIT countChanged();
    }
    return removed;
}

int TimelineModel::removeAuthor(const QString& accountId)
{
    if (accountId.isEmpty()) {
        return 0;
    }
    int removed = 0;
    for (qsizetype i = rows_.size() - 1; i >= 0; --i) {
        const models::Status& s = rows_.at(i).status;
        if (s.account.id == accountId || s.displayed().account.id == accountId) {
            removeRowAt(static_cast<int>(i));
            ++removed;
        }
    }
    if (removed > 0) {
        Q_EMIT countChanged();
    }
    return removed;
}

void TimelineModel::setQuote(const QString& quotedId,
                             const std::optional<models::Status>& quoted)
{
    if (quotedId.isEmpty()) {
        return;
    }
    const auto shared = quoted ? std::make_shared<const models::Status>(*quoted)
                               : std::shared_ptr<const models::Status>{};
    for (qsizetype i = 0; i < rows_.size(); ++i) {
        Row& row = rows_[i];
        const models::Status& s = row.status.displayed();
        if (s.quote || s.quoteOfId.value_or(QString()) != quotedId) {
            continue;
        }
        row.fetchedQuote = shared;
        row.quoteFailed = !shared;
        row.quoteRich = shared ? html::Parser::parseStatus(*shared) : html::RichText{};
        const QModelIndex idx = index(static_cast<int>(i));
        Q_EMIT dataChanged(idx, idx, {QuoteRole});
    }
}

QString TimelineModel::pendingQuoteId(const QString& statusId) const
{
    for (const Row& row : rows_) {
        const models::Status& s = row.status.displayed();
        if (s.id != statusId) {
            continue;
        }
        if (s.quote || row.fetchedQuote || row.quoteFailed || !s.quoteOfId
            || quoteStateBlocksFetch(s.quoteState)) {
            return {};
        }
        return *s.quoteOfId;
    }
    return {};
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
