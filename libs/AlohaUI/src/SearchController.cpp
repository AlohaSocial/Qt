// SPDX-License-Identifier: MIT
#include "aloha/ui/SearchController.h"

#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>

namespace aloha::ui {

namespace {
/// Long enough that a typed handle is one request, short enough that it does
/// not feel like a pause — 05 §8.
constexpr int kDebounceMs = 350;
constexpr int kResultLimit = 20;
}  // namespace

// ---- TagListModel ---------------------------------------------------------

TagListModel::TagListModel(QObject* parent) : QAbstractListModel(parent) {}

int TagListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(tags_.size());
}

QVariant TagListModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= tags_.size()) {
        return {};
    }
    const models::Tag& tag = tags_.at(index.row());
    switch (role) {
    case NameRole:      return u'#' + tag.name;
    case UrlRole:       return tag.url.toString();
    case UsesRole:      return tag.totalUses();
    case UsesTextRole:
        // 05 §8 — uses only. Nextcloud Social's `accounts` is always 0 and
        // rendering "0 people" next to a busy tag is worse than silence.
        return tag.totalUses() > 0 ? tr("%n post(s)", nullptr, tag.totalUses())
                                   : QString();
    case FollowingRole: return tag.following;
    case PlottableRole: return tag.historyIsPlottable();
    default:            return {};
    }
}

QHash<int, QByteArray> TagListModel::roleNames() const
{
    return {
        {NameRole, "name"},           {UrlRole, "url"},
        {UsesRole, "uses"},           {UsesTextRole, "usesText"},
        {FollowingRole, "following"}, {PlottableRole, "plottable"},
    };
}

void TagListModel::setTags(QList<models::Tag> tags)
{
    beginResetModel();
    tags_ = std::move(tags);
    endResetModel();
    Q_EMIT countChanged();
}

void TagListModel::clear() { setTags({}); }

QString TagListModel::nameAt(int row) const
{
    return row >= 0 && row < tags_.size() ? tags_.at(row).name : QString();
}

// ---- SearchController -----------------------------------------------------

SearchController::SearchController(QObject* parent) : QObject(parent)
{
    debounce_.setSingleShot(true);
    debounce_.setInterval(kDebounceMs);
    connect(&debounce_, &QTimer::timeout, this, &SearchController::runSearch);
}

void SearchController::setClient(network::ApiClient* client)
{
    client_ = client;
    accounts_.setClient(client);
    suggestions_.setClient(client);
    // A different server has different trends and a different idea of who to
    // suggest, so nothing carries over.
    discoveryLoaded_ = false;
    clear();
}

void SearchController::setSignedIn(bool value)
{
    if (signedIn_ == value) {
        return;
    }
    signedIn_ = value;
    discoveryLoaded_ = false;
    Q_EMIT stateChanged();
}

bool SearchController::hasResults() const
{
    return accounts_.rowCount() > 0 || tags_.rowCount() > 0
        || statuses_.rowCount() > 0;
}

void SearchController::setState(bool searching, const QString& error)
{
    searching_ = searching;
    error_ = error;
    Q_EMIT stateChanged();
}

void SearchController::setQuery(const QString& value)
{
    if (query_ == value) {
        return;
    }
    query_ = value;
    Q_EMIT queryChanged();

    if (query_.trimmed().isEmpty()) {
        debounce_.stop();
        clear();
        loadDiscovery();
        return;
    }
    debounce_.start();
}

void SearchController::searchNow()
{
    debounce_.stop();
    // The two shapes that have exactly one destination go straight there
    // rather than through a result list with one row in it — 05 §8.
    const QString trimmed = query_.trimmed();
    if (trimmed.startsWith(u'#') && trimmed.size() > 1
        && !trimmed.mid(1).contains(u' ')) {
        Q_EMIT hashtagRequested(trimmed.mid(1));
        return;
    }
    runSearch();
}

void SearchController::clear()
{
    accounts_.clear();
    tags_.clear();
    statuses_.setStatuses({});
    lastRun_.clear();
    setState(false, {});
}

void SearchController::runSearch()
{
    const QString trimmed = query_.trimmed();
    if (client_ == nullptr || trimmed.isEmpty()) {
        return;
    }
    if (trimmed == lastRun_ && hasResults()) {
        return;   // the debounce fired on an unchanged string
    }
    lastRun_ = trimmed;
    setState(true, {});

    // 05 §8 — `resolve` is only sent when signed in, because an anonymous
    // reader's search cannot cause this server to go and fetch a remote
    // account, and asking for it produces a 401 on some servers.
    client_->send(network::Endpoint::misc::search(trimmed, QString{}, signedIn_,
                                                  kResultLimit))
        .then(this, [this, trimmed](const network::Result<network::Response>& r) {
            if (lastRun_ != trimmed) {
                return;   // a newer search has already been issued
            }
            if (!r) {
                setState(false, r.error().serverMessage.isEmpty()
                                    ? r.error().toString()
                                    : r.error().serverMessage);
                return;
            }
            const QJsonObject object = r->object();
            accounts_.setAccounts(models::lossyArray<models::Account>(
                object.value(u"accounts").toArray()));
            tags_.setTags(
                models::lossyArray<models::Tag>(object.value(u"hashtags").toArray()));
            statuses_.setStatuses(models::lossyArray<models::Status>(
                object.value(u"statuses").toArray()));
            setState(false, {});
        });
}

void SearchController::loadDiscovery()
{
    if (client_ == nullptr || discoveryLoaded_) {
        return;
    }
    discoveryLoaded_ = true;

    // 02 §3's governing rule applies here as everywhere: neither route is
    // required, and a server that 404s both leaves the pane showing its
    // empty state rather than an error.
    client_->send(network::Endpoint::discovery::trendingTags())
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                return;
            }
            auto tags = models::lossyArray<models::Tag>(r->array());
            if (!tags.isEmpty()) {
                discoveryAvailable_ = true;
                Q_EMIT stateChanged();
            }
            trendingTags_.setTags(std::move(tags));
        });

    if (signedIn_) {
        client_->send(network::Endpoint::discovery::suggestions(20))
            .then(this, [this](const network::Result<network::Response>& r) {
                if (!r) {
                    return;
                }
                // v2 suggestions wrap each account in {source, account};
                // v1 returns bare accounts. Both are in the wild.
                QList<models::Account> accounts;
                for (const QJsonValue& value : r->array()) {
                    const QJsonObject object = models::readObject(value);
                    const QJsonObject inner = object.contains(u"account")
                                                  ? models::readObject(
                                                        object.value(u"account"))
                                                  : object;
                    if (auto account = models::Account::fromJson(inner)) {
                        accounts.append(std::move(account.value()));
                    }
                }
                if (!accounts.isEmpty()) {
                    discoveryAvailable_ = true;
                    Q_EMIT stateChanged();
                }
                suggestions_.setAccounts(std::move(accounts));
            });
    }
}

}  // namespace aloha::ui
