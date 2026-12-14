// SPDX-License-Identifier: MIT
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

void FeedController::configure(const models::ServerCapabilities& caps,
                               store::TimelineRepository* repo,
                               const QString& accountId, bool signedIn)
{
    capabilities_ = caps;
    repo_         = repo;
    accountId_    = accountId;
    signedIn_     = signedIn;

    const QString source = signedIn ? QStringLiteral("home")
                                    : QStringLiteral("public:federated");
    timelineKey_ = FeedSource::timelineKey(mode_, source);
    available_   = FeedSource::isAvailable(mode_, caps);
    sparse_      = FeedSource::resultsMayBeSparse(mode_, caps);
    Q_EMIT stateChanged();
}

void FeedController::clear()
{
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

    Endpoint endpoint = signedIn_ ? Endpoint::timelines::home(narrowing)
                                  : Endpoint::timelines::pub(false, narrowing);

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
    if (available_) {
        fetchPage(true);
    }
}

void FeedController::loadOlder()
{
    if (available_) {
        fetchPage(false);
    }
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

    auto handle = [this, atHead, pagesSoFar, collected](
                      const network::Result<network::Paginated<models::Status>>& r) mutable {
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
    bool gapInserted = false;
    if (repo_ != nullptr) {
        gapInserted = repo_->merge(accountId_, timelineKey_, statuses, atHead,
                                   pageWasFull).gapInserted;
        auto cached = repo_->statuses(accountId_, timelineKey_, 200);
        if (!cached.isEmpty()) {
            model_.setStatuses(std::move(cached));
        } else {
            model_.setStatuses(std::move(statuses));
        }
    } else {
        model_.setStatuses(std::move(statuses));
    }

    QString text = tr("%n post(s)", nullptr, model_.rowCount());
    if (gapInserted) {
        text += tr(" · gap inserted");
    }
    if (sparse_ && model_.rowCount() == 0) {
        // Said once, in the empty state, rather than on every refresh.
        text = tr("This server can't filter by media, so results may be sparse.");
    }
    setState(false, text);
}

}  // namespace aloha::ui
