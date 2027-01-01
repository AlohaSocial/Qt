// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SearchController.h"

#include "aloha/ui/ReplyGuard.h"

#include <QSettings>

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
    connect(&debounce_, &QTimer::timeout, this, [this] { runSearch(); });
}

void SearchController::setClient(network::ApiClient* client)
{
    client_ = client;
    accounts_.setClient(client);
    suggestions_.setClient(client);
    directory_.setClient(client);
    setAccount(accountId_, signedIn_);
}

void SearchController::setAccount(const QString& accountId, bool signedIn)
{
    ++generation_;
    accountId_ = accountId;
    signedIn_ = signedIn;
    // A different server has different trends and a different idea of who to
    // suggest, and what one account was looking for is not the next one's.
    debounce_.stop();
    if (!query_.isEmpty()) {
        query_.clear();
        Q_EMIT queryChanged();
    }
    discoveryLoaded_ = false;
    discoveryAvailable_ = false;
    trendingTags_.clear();
    trendingStatuses_.setStatuses({});
    trendingLinks_.clear();
    suggestions_.clear();
    directory_.clear();
    directoryOffset_ = 0;
    clear();
    // Until now these were one list for everybody at this computer.
    QSettings().remove(QStringLiteral("search/recent"));
    Q_EMIT discoveryChanged();
    Q_EMIT recentsChanged();
}

QString SearchController::recentsKey() const
{
    // Under the account's own settings, so it goes with the account.
    return QStringLiteral("accounts/%1/recentSearches")
        .arg(accountId_.isEmpty() ? QStringLiteral("local-public") : accountId_);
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
    const bool termsChanged = query_.trimmed() != value.trimmed();
    query_ = value;
    Q_EMIT queryChanged();
    if (!termsChanged) {
        return;
    }

    // Invalidate immediately, not when the debounce eventually fires: a
    // reply for the previous field value must never replace these rows.
    clear();
    if (query_.trimmed().isEmpty()) {
        loadDiscovery();
        return;
    }
    if (client_ != nullptr) {
        setState(true, {});
        debounce_.start();
    }
}

void SearchController::searchNow()
{
    debounce_.stop();
    // The two shapes that have exactly one destination go straight there
    // rather than through a result list with one row in it — 05 §8.
    const QString trimmed = query_.trimmed();
    if (trimmed.startsWith(u'#') && trimmed.size() > 1
        && !trimmed.mid(1).contains(u' ')) {
        clear();
        Q_EMIT hashtagRequested(trimmed.mid(1));
        return;
    }
    runSearch();
}

void SearchController::clear()
{
    ++searchGeneration_;
    debounce_.stop();
    exhausted_ = false;
    accounts_.clear();
    tags_.clear();
    statuses_.setStatuses({});
    lastRun_.clear();
    setState(false, {});
}

void SearchController::runSearch(bool resolve, int offset)
{
    const QString trimmed = query_.trimmed();
    if (client_ == nullptr || trimmed.isEmpty()) {
        return;
    }
    if (offset == 0 && !resolve && trimmed == lastRun_ && (searching_ || hasResults())) {
        return;   // the debounce fired on an unchanged string
    }
    lastRun_ = trimmed;
    const int generation = ++searchGeneration_;
    const QString scope = scope_;
    if (offset == 0) {
        exhausted_ = false;
        remember(trimmed);
    }
    setState(true, {});

    // 05 §8 — `resolve` is only sent when signed in, because an anonymous
    // reader's search cannot cause this server to go and fetch a remote
    // account. G73 — and only where it can find something: a handle or an
    // address, or when the person asks to look further.
    const bool looksRemote = trimmed.contains(u'@') || trimmed.startsWith(QLatin1String("http"));
    const bool doResolve = signedIn_ && (resolve || looksRemote);
    const QString type = scope == QLatin1String("all") ? QString() : scope;
    const int limit = kResultLimit;
    client_->send(network::Endpoint::misc::search(trimmed, type, doResolve, limit, offset))
        .then(this, [this, generation, scope, offset, limit](const network::Result<network::Response>& r) {
            if (generation != searchGeneration_) {
                return;   // query, scope, account or request has changed
            }
            if (!r) {
                setState(false, r.error().serverMessage.isEmpty()
                                    ? r.error().toString()
                                    : r.error().serverMessage);
                return;
            }
            const QJsonObject object = r->object();
            auto accounts = models::lossyArray<models::Account>(object.value(u"accounts").toArray());
            auto tags = models::lossyArray<models::Tag>(object.value(u"hashtags").toArray());
            auto statuses = models::lossyArray<models::Status>(object.value(u"statuses").toArray());
            const qsizetype got = scope == QLatin1String("accounts") ? accounts.size()
                                : scope == QLatin1String("hashtags") ? tags.size()
                                : statuses.size();
            exhausted_ = got < limit;
            if (offset == 0) {
                accounts_.setAccounts(std::move(accounts));
                tags_.setTags(std::move(tags));
                statuses_.setStatuses(std::move(statuses));
            } else {
                // A further page of one scope: appended to it.
                if (scope == QLatin1String("accounts")) {
                    accounts_.appendAccounts(std::move(accounts));
                } else if (scope == QLatin1String("hashtags")) {
                    auto all = tags_.tags();
                    all.append(tags);
                    tags_.setTags(std::move(all));
                } else {
                    auto all = statuses_.statuses();
                    all.append(statuses);
                    statuses_.setStatuses(std::move(all));
                }
            }
            setState(false, {});
        });
}

void SearchController::setScope(const QString& scope)
{
    static const QStringList scopes{QStringLiteral("all"), QStringLiteral("accounts"),
                                    QStringLiteral("hashtags"), QStringLiteral("statuses")};
    if (!scopes.contains(scope) || scope_ == scope) {
        return;
    }
    scope_ = scope;
    clear();
    runSearch();
}

void SearchController::loadMore()
{
    if (!canLoadMore() || searching_) {
        return;
    }
    const int have = scope_ == QLatin1String("accounts") ? accounts_.rowCount()
                   : scope_ == QLatin1String("hashtags") ? tags_.rowCount()
                   : statuses_.rowCount();
    runSearch(false, have);
}

void SearchController::lookUpElsewhere()
{
    debounce_.stop();
    lastRun_.clear();
    runSearch(true, 0);
}

QStringList SearchController::recentSearches() const
{
    return QSettings().value(recentsKey()).toStringList();
}

void SearchController::remember(const QString& query)
{
    QStringList recents = recentSearches();
    recents.removeAll(query);
    recents.prepend(query);
    while (recents.size() > 10) {
        recents.removeLast();
    }
    QSettings().setValue(recentsKey(), recents);
    Q_EMIT recentsChanged();
}

void SearchController::clearRecentSearches()
{
    QSettings().remove(recentsKey());
    Q_EMIT recentsChanged();
}

void SearchController::loadDirectory(const QString& order, bool local)
{
    if (client_ == nullptr) {
        return;
    }
    directoryOrder_ = order == QLatin1String("new") ? QStringLiteral("new") : QStringLiteral("active");
    directoryLocal_ = local;
    directoryOffset_ = 0;
    directory_.load(network::Endpoint::discovery::directory(directoryOrder_, local, 0));
}

void SearchController::loadMoreDirectory()
{
    if (client_ == nullptr) {
        return;
    }
    directoryOffset_ = directory_.rowCount();
    client_->send(network::Endpoint::discovery::directory(directoryOrder_, directoryLocal_,
                                                          directoryOffset_))
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (r) {
                directory_.appendAccounts(models::lossyArray<models::Account>(r->array()));
            }
        }));
}

void SearchController::dismissSuggestion(int row)
{
    const QString id = suggestions_.accountIdAt(row);
    if (client_ == nullptr || id.isEmpty()) {
        return;
    }
    suggestions_.takeAccount(id);
    client_->send(network::Endpoint::discovery::dismissSuggestion(id))
        .then(this, whileCurrent(generation_, [](const network::Result<network::Response>&) {}));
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
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                discoveryLoaded_ = false;   // asked again on the next visit
                return;
            }
            auto tags = models::lossyArray<models::Tag>(r->array());
            if (!tags.isEmpty()) {
                discoveryAvailable_ = true;
                Q_EMIT stateChanged();
            }
            trendingTags_.setTags(std::move(tags));
        }));

    // G73 — what is being shared, and which links.
    client_->send(network::Endpoint::discovery::trendingStatuses())
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (r) {
                trendingStatuses_.setStatuses(models::lossyArray<models::Status>(r->array()));
                Q_EMIT discoveryChanged();
            }
        }));
    client_->send(network::Endpoint::discovery::trendingLinks())
        .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
            if (!r) {
                return;
            }
            QVariantList links;
            for (const QJsonValue& v : r->array()) {
                const QJsonObject l = v.toObject();
                links.append(QVariantMap{{QStringLiteral("url"), l.value(u"url").toString()},
                                         {QStringLiteral("title"), l.value(u"title").toString()},
                                         {QStringLiteral("description"), l.value(u"description").toString()},
                                         {QStringLiteral("image"), l.value(u"image").toString()},
                                         {QStringLiteral("provider"), l.value(u"provider_name").toString()}});
            }
            trendingLinks_ = links;
            Q_EMIT discoveryChanged();
        }));

    if (signedIn_) {
        client_->send(network::Endpoint::discovery::suggestions(20))
            .then(this, whileCurrent(generation_, [this](const network::Result<network::Response>& r) {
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
            }));
    }
}

}  // namespace aloha::ui
