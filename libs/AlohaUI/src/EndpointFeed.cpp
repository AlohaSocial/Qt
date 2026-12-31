// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/EndpointFeed.h"

namespace aloha::ui {

namespace {
constexpr int kPageSize = 40;
}

EndpointFeed::EndpointFeed(QObject* parent) : QObject(parent) {}

void EndpointFeed::setClient(network::ApiClient* client)
{
    client_ = client;
    close();
}

void EndpointFeed::setState(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT stateChanged();
}

void EndpointFeed::show(const network::Endpoint& endpoint, const QString& title,
                        const QString& subtitle)
{
    source_ = endpoint;
    title_ = title;
    subtitle_ = subtitle;
    open_ = true;
    ++generation_;
    fetching_ = false;
    exhausted_ = false;
    nextCursor_.clear();
    model_.setStatuses({});
    Q_EMIT stateChanged();
    Q_EMIT opened();
    fetch(true);
}

void EndpointFeed::showBookmarks()
{
    show(network::Endpoint::timelines::bookmarks(), tr("Bookmarks"),
         // 05 §10 — worth saying once: a bookmark is private and a favourite
         // is not, and people conflate them.
         tr("Private to you."));
}

void EndpointFeed::showFavourites()
{
    show(network::Endpoint::timelines::favourites(), tr("Favorites"),
         tr("Posts you favorited. The author can see this."));
}

void EndpointFeed::showHashtag(const QString& tag)
{
    QString name = tag;
    while (name.startsWith(u'#')) {
        name.remove(0, 1);
    }
    if (name.isEmpty()) {
        return;
    }
    show(network::Endpoint::timelines::tag(name), u'#' + name);
}

void EndpointFeed::showList(const QString& listId, const QString& listTitle)
{
    if (listId.isEmpty()) {
        return;
    }
    show(network::Endpoint::timelines::list(listId), listTitle);
}

void EndpointFeed::close()
{
    if (!open_) {
        return;
    }
    open_ = false;
    ++generation_;
    fetching_ = false;
    title_.clear();
    subtitle_.clear();
    nextCursor_.clear();
    exhausted_ = false;
    model_.setStatuses({});
    setState(false, {});
}

void EndpointFeed::refresh()
{
    if (open_) {
        nextCursor_.clear();
        exhausted_ = false;
        fetch(true);
    }
}

void EndpointFeed::loadOlder()
{
    if (open_ && !exhausted_) {
        fetch(false);
    }
}

void EndpointFeed::fetch(bool atHead)
{
    if (client_ == nullptr || fetching_) {
        return;
    }
    const auto paging = source_.paging;
    const bool byLink = paging == network::Endpoint::Paging::Link;
    if (!atHead && byLink && nextCursor_.isEmpty()) {
        return;
    }
    fetching_ = true;
    setState(true, {});

    const int generation = generation_;
    auto handle = [this, atHead, byLink, paging, generation](
                      const network::Result<network::Paginated<models::Status>>& r) {
        if (generation != generation_) {
            return;   // closed, or another list, since
        }
        fetching_ = false;
        if (!r) {
            setState(false, r.error().serverMessage.isEmpty()
                                ? r.error().toString()
                                : r.error().serverMessage);
            return;
        }
        nextCursor_ = r->next.value_or(QUrl{});
        // 02 §4 — /bookmarks and /favourites page by their own internal ids
        // and expose them only in the Link header, so the absence of one is
        // the only reliable end-of-list signal here.
        exhausted_ = nextCursor_.isEmpty();
        if (!byLink) {
            // A route without the header is asked on until a page brings
            // nothing new.
            const QString last = r->items.isEmpty() ? QString() : r->items.last().id;
            exhausted_ = last.isEmpty()
                      || (!atHead && paging == network::Endpoint::Paging::MaxId && last == lastId_);
            lastId_ = last;
            loaded_ = (atHead ? 0 : loaded_) + static_cast<int>(r->items.size());
            if (exhausted_ && !atHead) {
                setState(false, {});
                return;
            }
        }
        if (atHead) {
            model_.setStatuses(r->items);
        } else {
            model_.appendStatuses(r->items);
        }
        setState(false, {});
    };

    if (atHead || !byLink) {
        network::Endpoint page = source_;
        page.paged(kPageSize,
                   !atHead && paging == network::Endpoint::Paging::MaxId ? lastId_ : QString());
        page.withQueryIf(!atHead && paging == network::Endpoint::Paging::Offset,
                         QStringLiteral("offset"), QString::number(loaded_));
        client_->statuses(page).then(this, handle);
    } else {
        client_->statuses(nextCursor_, source_.auth).then(this, handle);
    }
}

}  // namespace aloha::ui
