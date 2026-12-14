// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/FeedController.h"

namespace aloha::ui {

using models::FeedMode;
using models::FeedSource;
using network::Endpoint;

namespace {
constexpr int kPageSize = 40;
}

FeedController::FeedController(FeedMode mode, network::ApiClient* client,
                               QObject* parent)
    : QObject(parent), mode_(mode), client_(client)
{
    // G78 — the media modes read public timelines; filters apply as there.
    model_.setFilterContext(models::FilterContext::PublicTimelines);
}

QString FeedController::modeName() const
{
    switch (mode_) {
    case FeedMode::Home:   return tr("My Feed");
    case FeedMode::Photos: return tr("Photos");
    case FeedMode::Video:  return tr("Videos");
    case FeedMode::Shorts: return tr("Shorts");
    case FeedMode::News:   return tr("News");
    case FeedMode::Audio:  return tr("Audio");
    }
    return {};
}

QVariantList FeedController::sourceChoicesFor(const models::ServerCapabilities& caps,
                                              bool signedIn)
{
    // The web app's names, and its "About this feed" sentences.
    const struct {
        const char* key;
        QString name;
        QString description;
    } all[] = {
        {"home", tr("My Feed"),
         tr("Posts from the people and hashtags you follow, newest first.")},
        {"local", tr("Local"), tr("Public posts from everybody on this server, newest first.")},
        {"federated", tr("Global"),
         tr("Public posts from other servers that reach this one, newest first.")},
        {"interests", tr("For you"),
         // What the server ranks by since it stopped taking hand-made
         // interests (the Apple app says the same, AlohaSocial/Apple#66).
         tr("Posts ranked for you from the people you follow, what you read and what is popular.")},
    };
    QVariantList out;
    for (const auto& s : all) {
        const QString key = QString::fromLatin1(s.key);
        if (sourceAvailable(caps, key, signedIn)) {
            out.append(QVariantMap{{QStringLiteral("key"), key},
                                   {QStringLiteral("name"), s.name},
                                   {QStringLiteral("description"), s.description}});
        }
    }
    return out;
}

QString FeedController::resolveSource(const models::ServerCapabilities& caps, bool signedIn,
                                      const QString& preferred)
{
    if (!preferred.isEmpty() && sourceAvailable(caps, preferred, signedIn)) {
        return preferred;
    }
    for (const QString& s : {QStringLiteral("home"), QStringLiteral("local"),
                             QStringLiteral("federated")}) {
        if (caps.feedSourceAvailable(s, signedIn)) {
            return s;
        }
    }
    // Nothing is readable (a guest on a server that keeps both public
    // timelines to its members): Global, which will say so when asked.
    return QStringLiteral("federated");
}

bool FeedController::sourceAvailable(const models::ServerCapabilities& caps, const QString& key,
                                     bool signedIn)
{
    // G13 — For you is Nextcloud Social's, and the reader's own.
    if (key == QLatin1String("interests")) {
        return signedIn && caps.isNextcloudSocial();
    }
    return caps.feedSourceAvailable(key, signedIn);
}

QString FeedController::sourceKey(const QString& source)
{
    if (source == QLatin1String("home") || source == QLatin1String("interests")) {
        return source;
    }
    return source == QLatin1String("local") ? QStringLiteral("public:local")
                                            : QStringLiteral("public:federated");
}

Endpoint FeedController::sourceEndpoint(const QString& source, network::TimelineNarrowing n)
{
    if (source == QLatin1String("home")) {
        return Endpoint::timelines::home(n);
    }
    if (source == QLatin1String("interests")) {
        return Endpoint::timelines::interests(n);
    }
    return Endpoint::timelines::pub(source == QLatin1String("local"), n);
}

QVariantList FeedController::sourceChoices() const
{
    return sourceChoicesFor(capabilities_, signedIn_);
}

void FeedController::configure(const models::ServerCapabilities& caps,
                               store::TimelineRepository* repo,
                               const QString& accountId, bool signedIn,
                               const QString& preferredSource, bool frozen)
{
    ++generation_;
    fetching_ = false;
    frozen_ = frozen;
    capabilities_ = caps;
    repo_         = repo;
    accountId_    = accountId;
    signedIn_     = signedIn;

    const QString before = source_;
    source_      = resolveSource(caps, signedIn, preferredSource);
    timelineKey_ = FeedSource::timelineKey(mode_, sourceKey(source_));
    available_   = FeedSource::isAvailable(mode_, caps);
    sparse_      = FeedSource::resultsMayBeSparse(mode_, caps);
    Q_EMIT stateChanged();
    if (before != source_) {
        Q_EMIT sourceChanged();
    }
}

void FeedController::setSource(const QString& source)
{
    if (source == source_ || !capabilities_.feedSourceAvailable(source, signedIn_)) {
        return;
    }
    source_ = source;
    timelineKey_ = FeedSource::timelineKey(mode_, sourceKey(source_));
    // What this source cached last time shows at once; the refresh brings
    // it up to date.
    QList<TimelineModel::Entry> cached;
    if (repo_ != nullptr) {
        for (models::Status& s : repo_->statuses(accountId_, timelineKey_, 200)) {
            cached.append({QString(), std::move(s)});
        }
    }
    model_.setStatuses({});
    model_.setEntries(cached);
    Q_EMIT sourceChanged();
    Q_EMIT sourceChosen(source_);
    Q_EMIT stateChanged();
    fetching_ = false;
    refresh();
}

void FeedController::clear()
{
    ++generation_;
    fetching_ = false;
    model_.setStatuses({});
    setState(false, {});
}

void FeedController::setState(bool loading, const QString& text)
{
    loading_ = loading;
    statusText_ = text;
    Q_EMIT stateChanged();
}

Endpoint FeedController::buildEndpoint(bool atHead) const
{
    Endpoint::timelines::Narrowing narrowing;
    // Only ever sent where the capability probe found them — 06 §2.
    narrowing.onlyMedia = mode_ == FeedMode::Photos && capabilities_.onlyMediaFilter;
    narrowing.onlyNews  = mode_ == FeedMode::News   && capabilities_.onlyNewsFilter;
    narrowing.onlyVideo = (mode_ == FeedMode::Video || mode_ == FeedMode::Shorts)
                       && capabilities_.onlyVideoFilter;

    Endpoint endpoint = sourceEndpoint(source_, narrowing);

    const QString newest = repo_ ? repo_->newestId(accountId_, timelineKey_) : QString();
    const QString oldest = repo_ ? repo_->oldestId(accountId_, timelineKey_) : QString();

    // 08 §8 rule 1 — never insert without an anchor.
    const int factor = FeedSource::overFetchFactor(mode_, capabilities_);
    const int limit  = std::min(50, kPageSize * std::max(1, factor) / factor);
    if (atHead) {
        endpoint.paged(limit, {}, newest);
    } else {
        endpoint.paged(limit, oldest);
    }
    return endpoint;
}

void FeedController::refresh()
{
    if (frozen_) {
        showCache();
    } else if (available_) {
        fetchPage(true);
    }
}

void FeedController::loadOlder()
{
    if (available_ && !frozen_) {
        fetchPage(false);
    }
}

void FeedController::showCache()
{
    QList<TimelineModel::Entry> entries;
    if (repo_ != nullptr) {
        for (models::Status& s : repo_->statuses(accountId_, timelineKey_, 200)) {
            entries.append({QString(), std::move(s)});
        }
    }
    model_.setEntries(entries);
    setState(false, {});
}

void FeedController::fetchPage(bool atHead)
{
    if (fetching_ || client_ == nullptr || client_->apiBase().isEmpty()) {
        return;
    }
    fetching_ = true;
    setState(true, tr("Loading…"));
    runOverFetch(atHead, {}, 0, {});
}

void FeedController::runOverFetch(bool atHead, const QUrl& cursor, int pagesSoFar,
                                  QList<models::Status> collected)
{
    const bool filterLocally = !FeedSource::serverNarrows(mode_, capabilities_)
                            && mode_ != FeedMode::Home;

    const QString key = timelineKey_;
    const int generation = generation_;
    auto handle = [this, atHead, pagesSoFar, collected, key, generation](
                      const network::Result<network::Paginated<models::Status>>& r) mutable {
        if (key != timelineKey_ || generation != generation_) {
            return;   // the source or the account changed while it was on its way
        }
        if (!r) {
            fetching_ = false;
            setState(false, r.error().serverMessage.isEmpty()
                                ? r.error().toString() : r.error().serverMessage);
            return;
        }
        const bool upstreamFull = r->items.size() >= kPageSize;
        const bool localFilter = !FeedSource::serverNarrows(mode_, capabilities_)
                              && mode_ != FeedMode::Home;

        for (const models::Status& s : r->items) {
            // 06 §2 — a filtered-out status is still cached as a status row
            // (Home may need it) but gets no entry in this mode's timeline.
            if (!localFilter || FeedSource::matches(mode_, s)) {
                collected.append(s);
            }
        }

        const int pages = pagesSoFar + 1;
        const bool wantMore = localFilter
                           && collected.size() < kPageSize
                           && pages < FeedSource::kMaxUpstreamPages
                           && upstreamFull
                           && r->next.has_value();

        if (wantMore) {
            // 06 §2 — the cursor from the LAST upstream page fetched is what
            // the mode pages from, so no rows are skipped.
            runOverFetch(atHead, *r->next, pages, std::move(collected));
            return;
        }
        fetching_ = false;
        publish(std::move(collected), atHead, upstreamFull);
    };

    Q_UNUSED(filterLocally)
    if (cursor.isEmpty()) {
        client_->statuses(buildEndpoint(atHead)).then(this, handle);
    } else {
        client_->statuses(cursor).then(this, handle);
    }
}

void FeedController::publish(QList<models::Status> statuses, bool atHead,
                             bool pageWasFull)
{
    // The head is asked for with min_id = the newest cached post, so it
    // joins the cache: anchored, no gap.
    if (repo_ != nullptr) {
        repo_->merge(accountId_, timelineKey_, statuses, atHead, pageWasFull, true);
        auto cached = repo_->statuses(accountId_, timelineKey_, 200);
        if (!cached.isEmpty()) {
            statuses = std::move(cached);
        }
    }
    // In place rather than a reset, so a refresh does not scroll the mode
    // back to its top.
    QList<TimelineModel::Entry> entries;
    entries.reserve(statuses.size());
    for (models::Status& s : statuses) {
        entries.append({QString(), std::move(s)});
    }
    model_.setEntries(entries);

    QString text = tr("%n post(s)", nullptr, model_.rowCount());
    if (sparse_ && model_.rowCount() == 0) {
        // Said once, in the empty state, rather than on every refresh.
        text = tr("This server can't filter by media, so results may be sparse.");
    }
    setState(false, text);
}

}  // namespace aloha::ui
