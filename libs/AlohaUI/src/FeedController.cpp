// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/FeedController.h"

#include "aloha/ui/CachedEntries.h"

#include <algorithm>

namespace aloha::ui {

using models::FeedMode;
using models::FeedSource;
using network::Endpoint;

namespace {
constexpr int kPageSize = 40;
constexpr int kShownAtFirst = 200;
/// A search the mode does itself stops once it has this many.
constexpr int kEnough = 20;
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

QString FeedController::cacheKey() const
{
    // Do not mix statuses guessed by the old local classifier with the
    // server's authoritative Shorts classification. Keep "interests" at
    // the end for the repository's server-ordered cursor handling.
    QString key = sourceKey(source_);
    if (mode_ == FeedMode::Shorts && capabilities_.onlyShortFilter) {
        key.prepend(QStringLiteral("server-shorts-v1:"));
    }
    return FeedSource::timelineKey(mode_, key);
}

void FeedController::startOver()
{
    ++generation_;
    fetching_ = false;
    loading_ = false;
    offline_ = false;
    exhausted_ = false;
    foundNothing_ = false;
    wanted_ = false;
    errorText_.clear();
    shownLimit_ = kShownAtFirst;
    resumeAt_.clear();
    resumeUnder_.clear();
    olderFailed_.invalidate();
}

void FeedController::configure(const models::ServerCapabilities& caps,
                               store::TimelineRepository* repo,
                               const QString& accountId, bool signedIn,
                               const QString& preferredSource, bool frozen)
{
    const QString keyBefore = timelineKey_;
    const QString accountBefore = accountId_;
    const bool wasWanted = wanted_;
    const bool wasConfigured = configured_;
    configured_ = true;
    frozen_ = frozen;
    capabilities_ = caps;
    repo_         = repo;
    accountId_    = accountId;
    signedIn_     = signedIn;

    const QString before = source_;
    source_      = resolveSource(caps, signedIn, preferredSource);
    timelineKey_ = cacheKey();
    available_   = FeedSource::isAvailable(mode_, caps);
    sparse_      = FeedSource::resultsMayBeSparse(mode_, caps);
    startOver();
    // The same list, for which the server's word changed: what is on screen
    // stays, and a page that was under way is asked for again.
    const bool same = keyBefore == timelineKey_ && accountBefore == accountId_;
    if (!same) {
        model_.setStatuses({});
    }
    Q_EMIT stateChanged();
    if (before != source_) {
        Q_EMIT sourceChanged();
    }
    if (wasWanted && (same || accountBefore == accountId_ || !wasConfigured)) {
        refresh();
    }
}

void FeedController::setSource(const QString& source)
{
    if (source == source_ || !sourceAvailable(capabilities_, source, signedIn_)) {
        return;
    }
    source_ = source;
    timelineKey_ = cacheKey();
    startOver();
    // Never another source's posts under this one's name.
    model_.setStatuses({});
    Q_EMIT sourceChanged();
    Q_EMIT sourceChosen(source_);
    refresh();
}

void FeedController::clear()
{
    configured_ = false;
    startOver();
    model_.setStatuses({});
    setState(false, {});
}

void FeedController::setState(bool loading, const QString& text)
{
    loading_ = loading;
    statusText_ = text;
    Q_EMIT stateChanged();
}

QString FeedController::countText() const
{
    return model_.rowCount() == 0 ? QString() : tr("%n post(s)", nullptr, model_.rowCount());
}

bool FeedController::picksLocally() const
{
    return mode_ != FeedMode::Home && !FeedSource::serverNarrows(mode_, capabilities_);
}

Endpoint FeedController::endpoint() const
{
    Endpoint::timelines::Narrowing narrowing;
    // Only ever sent where the capability probe found them — 06 §2.
    const bool serverShorts = mode_ == FeedMode::Shorts && capabilities_.onlyShortFilter;
    narrowing.onlyMedia = serverShorts || (mode_ == FeedMode::Photos && capabilities_.onlyMediaFilter);
    narrowing.onlyShort = serverShorts;
    narrowing.onlyNews  = mode_ == FeedMode::News   && capabilities_.onlyNewsFilter;
    narrowing.onlyVideo = (mode_ == FeedMode::Video || mode_ == FeedMode::Shorts)
                       && !serverShorts && capabilities_.onlyVideoFilter;
    return sourceEndpoint(source_, narrowing);
}

void FeedController::showCache(const std::optional<QSet<QString>>& changed)
{
    if (repo_ == nullptr) {
        return;
    }
    QList<store::TimelineRow> rows = repo_->rows(accountId_, timelineKey_, shownLimit_);
    const auto hole = std::ranges::find_if(rows, &store::TimelineRow::isGapMarker);
    rows.erase(hole, rows.end());
    model_.setEntries(cachedEntries(*repo_, accountId_, model_, rows, changed));
}

void FeedController::refresh()
{
    // "Connected" can be emitted before the account's feeds are wired.
    // Remember the first visit rather than querying with an empty cache
    // key or the previous account's capabilities.
    if (!configured_) {
        wanted_ = true;
        return;
    }
    if (!available_) {
        return;
    }
    // What was cached shows first, whether or not there is a network.
    if (!wanted_ || frozen_) {
        wanted_ = true;
        showCache();
        setState(loading_, countText());
    }
    if (frozen_ || fetching_ || client_ == nullptr || client_->apiBase().isEmpty()) {
        return;
    }
    // The newest page as it is now, not what came after the newest cached
    // post: that answers with the oldest of them, and never catches up.
    Search search;
    if (repo_ != nullptr && !ranked()) {
        search.downTo = repo_->newestId(accountId_, timelineKey_);
    }
    start(std::move(search), {});
}

void FeedController::loadOlder()
{
    if (!available_ || fetching_ || !wanted_ || repo_ == nullptr) {
        return;
    }
    const QList<store::TimelineRow> rows = repo_->rows(accountId_, timelineKey_, shownLimit_);
    const auto hole = std::ranges::find_if(rows, &store::TimelineRow::isGapMarker);
    if (hole == rows.end() && repo_->count(accountId_, timelineKey_) > shownLimit_) {
        shownLimit_ += kPageSize;
        showCache(QSet<QString>{});
        setState(false, countText());
        return;
    }
    if (frozen_ || exhausted_ || client_->apiBase().isEmpty()
        || (olderFailed_.isValid() && !olderFailed_.hasExpired(10000))) {
        return;
    }

    Search search;
    QString under;
    if (!resumeAt_.isEmpty() && resumeUnder_.isEmpty()) {
        // The newest posts were not found yet; the search goes on.
        search.downTo = repo_->newestId(accountId_, timelineKey_);
    } else if (hole != rows.end()) {
        const auto bounds = repo_->gapBounds(accountId_, timelineKey_, hole->statusId);
        if (!bounds) {
            showCache(QSet<QString>{});
            return;
        }
        search.part = Part::Gap;
        search.gapId = hole->statusId;
        search.downTo = bounds->below;
        under = bounds->above;
    } else {
        search.part = Part::Tail;
        under = repo_->oldestId(accountId_, timelineKey_);
        if (under.isEmpty()) {
            refresh();
            return;
        }
    }
    if (!resumeAt_.isEmpty() && resumeUnder_ == under) {
        start(std::move(search), resumeAt_);
        return;
    }
    if (ranked()) {
        return;   // paged by the server's cursor alone, which a refresh brings
    }
    fetching_ = true;
    setState(true, tr("Loading…"));
    resumeUnder_ = under;
    network::Endpoint page = endpoint();
    page.paged(kPageSize, under);
    read(page, std::move(search));
}

void FeedController::resume()
{
    if (!wanted_) {
        return;
    }
    ++generation_;
    fetching_ = false;
    loading_ = false;
    olderFailed_.invalidate();
    refresh();
}

void FeedController::start(Search search, const QUrl& from)
{
    fetching_ = true;
    setState(true, tr("Loading…"));
    if (!from.isEmpty()) {
        read(from, std::move(search));
        return;
    }
    network::Endpoint page = endpoint();
    page.paged(kPageSize);
    read(page, std::move(search));
}

void FeedController::read(const network::Endpoint& page, Search search)
{
    client_->statuses(page).then(this, [this, generation = generation_,
                                        search = std::move(search)](
                                           const network::Result<
                                               network::Paginated<models::Status>>& r) {
        if (generation == generation_) {
            adopt(r, search);
        }
    });
}

void FeedController::read(const QUrl& page, Search search)
{
    client_->statuses(page).then(this, [this, generation = generation_,
                                        search = std::move(search)](
                                           const network::Result<
                                               network::Paginated<models::Status>>& r) {
        if (generation == generation_) {
            adopt(r, search);
        }
    });
}

void FeedController::failed(const network::ApiError& error)
{
    fetching_ = false;
    offline_ = error.kind == network::ApiError::Kind::Transport;
    errorText_ = offline_ ? QString()
               : error.serverMessage.isEmpty() ? error.toString() : error.serverMessage;
    olderFailed_.start();
    setState(false, offline_ ? tr("Offline") : tr("Couldn't refresh: %1").arg(errorText_));
}

void FeedController::adopt(const network::Result<network::Paginated<models::Status>>& r,
                           Search search)
{
    if (!r) {
        // What the search had found is asked for again next time: without
        // the rest, nobody could say whether something is missing.
        failed(r.error());
        return;
    }
    // 06 §2 — a post that is not this mode's gets no entry in its timeline.
    const bool pick = picksLocally();
    for (const models::Status& s : r->items) {
        if (!pick || FeedSource::matches(mode_, s)) {
            search.found.append(s);
        }
    }
    ++search.pages;
    const bool more = r->next.has_value() || r->items.size() >= kPageSize;
    const bool met = !search.downTo.isEmpty() && !r->items.isEmpty()
                  && !models::isNewerId(r->items.last().id, search.downTo);
    // A server that left out everything on a page still names the next one.
    if ((pick || search.found.isEmpty()) && !met && r->next && search.found.size() < kEnough
        && search.pages < FeedSource::kMaxUpstreamPages) {
        read(*r->next, std::move(search));
        return;
    }
    finish(search, met, more, r->next.value_or(QUrl()));
}

void FeedController::finish(const Search& search, bool met, bool more, const QUrl& next)
{
    fetching_ = false;
    offline_ = false;
    errorText_.clear();
    olderFailed_.invalidate();
    foundNothing_ = search.found.isEmpty() && more && !met;

    if (repo_ == nullptr) {
        model_.setStatuses(search.found);
        setState(false, countText());
        return;
    }

    switch (search.part) {
    case Part::Head: {
        const auto merged = repo_->merge(accountId_, timelineKey_, search.found, true,
                                         more && !met, met);
        shownLimit_ += merged.inserted;
        const bool whole = !more && !met;
        if (whole || ranked()) {
            exhausted_ = !more;
        }
        if (ranked()) {
            shownLimit_ = kShownAtFirst;
            resumeAt_ = next;
            resumeUnder_ = repo_->oldestId(accountId_, timelineKey_);
        } else if (more && !met) {
            // Below the page if it left a hole, or from here down if it held
            // nothing for this mode.
            resumeAt_ = next;
            resumeUnder_ = search.found.isEmpty() ? QString() : search.found.last().id;
        } else if (resumeUnder_.isEmpty()) {
            resumeAt_.clear();
        }
        break;
    }
    case Part::Gap: {
        const bool closes = met || !more;
        if (!search.found.isEmpty() || closes) {
            shownLimit_ += repo_->fillGap(accountId_, timelineKey_, search.gapId, search.found,
                                          !closes).inserted;
        }
        resumeAt_ = closes ? QUrl() : next;
        if (!search.found.isEmpty()) {
            resumeUnder_ = search.found.last().id;
        }
        break;
    }
    case Part::Tail:
        shownLimit_ += repo_->merge(accountId_, timelineKey_, search.found, false, more)
                           .inserted;
        exhausted_ = !more;
        resumeAt_ = next;
        if (!search.found.isEmpty()) {
            resumeUnder_ = search.found.last().id;
        }
        break;
    }
    showCache(idsIn(search.found));
    setState(false, countText());
}

}  // namespace aloha::ui
